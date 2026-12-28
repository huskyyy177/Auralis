/* Stereo 48 kHz streaming API. GNU Library General Public License v2 or later.
 * Auralis port, 2026-12-28. Use a single owner per instance. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#ifdef AURALIS_PEAQ_BUILD
#define PEAQ_API __declspec(dllexport)
#else
#define PEAQ_API __declspec(dllimport)
#endif
typedef struct _GstPeaq GstPeaq;
typedef struct {
    unsigned fft_frames,filter_frames;
    int count;
    double mov[11],di,odg;
} AuralisPeaqOutput;
PEAQ_API GstPeaq *auralis_peaq_create(int advanced,double spl);
PEAQ_API void auralis_peaq_destroy(GstPeaq *instance);
PEAQ_API void auralis_peaq_add(GstPeaq *instance,const float *a,const float *b,unsigned frames);
PEAQ_API int auralis_peaq_finish(GstPeaq *instance,AuralisPeaqOutput *output);
#ifdef __cplusplus
}
#endif
