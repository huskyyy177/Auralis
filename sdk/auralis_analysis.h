/* Auralis analysis plug-in SDK, protocol 1. Stream format for local analyzers.
 * Native Windows x64 process. Include in a single C11 or C++17 source file.
 * stdin contains the header, named double parameters, and PCM blocks.
 * Write a single UTF-8 JSON object to stdout at EOF. Use stderr for errors.
 */
#ifndef AURALIS_ANALYSIS_H
#define AURALIS_ANALYSIS_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

#define AURALIS_ANALYSIS_VERSION 1u
#define AURALIS_MAX_PARAMETERS 24u
#define AURALIS_MAX_FRAMES 4096u
#define AURALIS_MAX_CHANNELS 24u
#define AURALIS_MAGIC "AURANL01"
#pragma pack(push,8)
typedef struct AuralisAnalysisHeader {
    char magic[8];
    uint32_t version, header_size, sample_rate, channels, block_frames, parameter_count;
    uint64_t expected_frames; /* hint, use accumulated count for actual length */
    double start_seconds;
} AuralisAnalysisHeader;
typedef struct AuralisParameter {char name[48]; double value;} AuralisParameter;
#pragma pack(pop)
typedef struct AuralisStream {
    AuralisAnalysisHeader header;
    AuralisParameter parameters[AURALIS_MAX_PARAMETERS];
    uint64_t frames;
} AuralisStream;

#if defined(__cplusplus)
static_assert(sizeof(AuralisAnalysisHeader)==48 && sizeof(AuralisParameter)==56,"Invalid wire layout");
#endif
static inline int auralis_open(AuralisStream *s) {
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    memset(s,0,sizeof(*s));
    if(fread(&s->header,sizeof(s->header),1,stdin)!=1 ||
       memcmp(s->header.magic,AURALIS_MAGIC,8)!=0 ||
       s->header.version!=AURALIS_ANALYSIS_VERSION || s->header.header_size!=sizeof(s->header) ||
       s->header.channels<1 || s->header.channels>AURALIS_MAX_CHANNELS ||
       s->header.sample_rate<1000 || s->header.block_frames<1 || s->header.block_frames>AURALIS_MAX_FRAMES ||
       s->header.parameter_count>AURALIS_MAX_PARAMETERS)return 0;
    for(uint32_t i=0;i<s->header.parameter_count;++i) {
        if(fread(&s->parameters[i],sizeof(AuralisParameter),1,stdin)!=1)return 0;
        s->parameters[i].name[47]=0;
    }
    return 1;
}
static inline double auralis_parameter(const AuralisStream *s,const char *name,double fallback) {
    for(uint32_t i=0;i<s->header.parameter_count;++i)
        if(strcmp(s->parameters[i].name,name)==0)return s->parameters[i].value;
    return fallback;
}
/* buffer must hold header.block_frames * header.channels float samples.
 * Positive return is the number of frames. 0 = success, -1 = broken stream. */
static inline int auralis_next(AuralisStream *s,float *buffer) {
    uint32_t n=0;
    if(fread(&n,4,1,stdin)!=1 || n>s->header.block_frames)return -1;
    if(n && fread(buffer,sizeof(float)*s->header.channels,n,stdin)!=n)return -1;
    s->frames+=n;
    return (int)n;
}
#endif
