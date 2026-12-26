/*
 * Single-segment DST unpacker, ISO/IEC 14496-3 part 3 subpart 10.
 * Adapted for bounded byte views and raw DSD output from FFmpeg's dstdec.c
 * Copyright (c) 2014 Peter Ross <pross@xvid.org>
 * Auralis C++ adaptation, 2026. LGPL-2.1-or-later.
 *
 * This file is free software, distributed without any warranty, including
 * merchantability or fitness for a particular purpose. See licenses/FFmpeg.txt.
 */
#include "Dsd.h"
#include <bit>

namespace audio {
namespace {

struct FormatError {};
class Bits {
    const uint8_t *data;
    int remaining,position=0;
public:
    explicit Bits(QByteArrayView v):data(reinterpret_cast<const uint8_t*>(v.data())),remaining(int(v.size())*8){}
    unsigned get(int n,bool allowEnd=false) {
        // The arithmetic decoder may refill at most a code register past EOF.
        if(remaining<n && (!allowEnd || n-remaining>16))throw FormatError{};
        int count=std::max(0,std::min(remaining,n));
        remaining-=n;
        unsigned value=0;
        for(int j=count;j>0;) {
            int take=std::min(j,8-(position&7));
            value=(value<<take)|((data[position/8]>>(8-(position&7)-take)) & ((1u<<take)-1));
            position+=take;j-=take;
        }
        return value<<(n-count);
    }
    int residual(int k) {
        int q=0;
        while(!get(1))if(++q>1024)throw FormatError{};
        int r=(q<<k)+int(get(k));
        return r && get(1)?-r:r;
    }
};
struct Mapping {
    int count=1;
    std::array<int,6> index{};
    void read(Bits &bits,int channels) {
        if(bits.get(1))return;
        for(int c=1;c<channels;++c) {
            const int n=bits.get(std::bit_width(unsigned(count)));
            if(n>count)throw FormatError{};
            if(n==count)++count;
            index[c]=n;
        }
    }
};
struct Table {
    int length=0;
    std::array<int,128> coeff{};
    void parse(Bits &bits,bool fir) {
        constexpr int predictor[2][3][3]={{{-8,0,0},{-16,8,0},{-24,24,-8}},
                                          {{-8,0,0},{-16,8,0},{-9,-5,6}}};
        length=int(bits.get(fir?7:6))+1;
        bool coded=bits.get(1);
        int count=coded?int(bits.get(2))+1:length;
        if(coded && (count>3 || count>length))throw FormatError{};
        for(int i=0;i<count;++i) {
            auto v=int(bits.get(fir?9:7));
            coeff[i]=fir?(v<256?v:v-512):v+1;
        }
        if(!coded)return;
        const int k=bits.get(3);
        for(int i=count;i<length;++i) {
            int x=0;
            for(int j=0;j<count;++j)x+=predictor[fir][count-1][j]*coeff[i-j-1];
            const int v=bits.residual(k)-(x>=0?(x+4)/8:-((-x+3)/8));
            if(fir?(v< -256 || v>255):(v<1 || v>128))throw FormatError{};
            coeff[i]=v;
        }
    }
};
struct Arithmetic {
    Bits &bits;
    unsigned range=4095,code;
    explicit Arithmetic(Bits &b):bits(b),code(b.get(12,true)){}
    int decode(unsigned probability) {
        const unsigned upper=((range>>8)|((range>>7)&1))*probability;
        const unsigned lower=range-upper;
        bool value=code<lower;
        if(value)range=lower;
        else {code-=lower;range=upper;}
        if(range<2048) {
            const int n=12-std::bit_width(range);
            if(n>11)throw FormatError{};
            range<<=n;code=(code<<n)|bits.get(n,true);
        }
        return value;
    }
};
struct Filter {
    std::array<std::array<int16_t,256>,16> prediction;
    int bytes;
    void init(const Table &t) {
        bytes=(t.length+7)/8;
        for(int j=0;j<bytes;++j) {
            auto &values=prediction[j];
            int base=0;
            for(int k=0;k<8;++k)base-=t.coeff[j*8+k];
            values[0]=int16_t(base);
            for(unsigned i=1;i<256;++i) {
                int k=std::countr_zero(i);
                values[i]=int16_t(values[i&(i-1)]+2*t.coeff[j*8+k]);
            }
        }
    }
    int16_t sum(uint64_t lo,uint64_t hi) const {
        int v=0;
        for(int i=0;i<std::min(8,bytes);++i,lo>>=8)v+=prediction[i][lo&255];
        for(int i=8;i<bytes;++i,hi>>=8)v+=prediction[i][hi&255];
        return int16_t(v);
    }
};
struct Lane {
    uint64_t low=0xAAAAAAAAAAAAAAAAull,high=low;
    bool half=false;
};
}
bool decodeDst(QByteArrayView frame,uint8_t *out,int size,int channels) try {
    if(!out || channels<1 || channels>6 || size<1 || size>37632 || frame.size()<2 || frame.size()>262144)return false;
    if(!(frame[0]&128)) {
        if((frame[0]&63)!=0 || frame.size()!=1+size*channels)return false;
        std::memcpy(out,frame.data()+1,size*channels);
        return true;
    }
    Bits bits(frame);
    if(bits.get(4)!=15)return false; // one common segment
    const bool shared=bits.get(1);
    Mapping fir,p;
    fir.read(bits,channels);
    if(shared)p=fir;
    else p.read(bits,channels);
    std::array<Lane,6> state;
    for(int i=0;i<channels;++i)state[i].half=bits.get(1);
    std::array<Table,6> taps,prob;
    std::array<Filter,6> filters;
    for(int i=0;i<fir.count;++i){taps[i].parse(bits,true);filters[i].init(taps[i]);}
    for(int i=0;i<p.count;++i)prob[i].parse(bits,false);
    if(bits.get(1))return false;
    Arithmetic coder(bits);
    coder.decode((reversedDsd[taps[0].coeff[0]&127]>>1)+1);
    std::memset(out,0,size*channels);
    for(int t=0;t<size*8;++t)for(int c=0;c<channels;++c) {
        auto &lane=state[c];
        const auto &table=prob[p.index[c]];
        const auto pred=filters[fir.index[c]].sum(lane.low,lane.high);
        const int probability=lane.half && t<taps[fir.index[c]].length?128:
            table.coeff[std::min(table.length-1,std::abs(int(pred))/8)];
        int bit=(pred<0)^coder.decode(probability);
        out[(t/8)*channels+c]|=uint8_t(bit<<(7-(t&7)));
        lane.high=(lane.high<<1)|(lane.low>>63);
        lane.low=(lane.low<<1)|bit;
    }
    return true;
} catch(FormatError) {return false;}
}
