#pragma once
#include <algorithm>
#include <cmath>

namespace audio {
// Change only the monitoring branch. Both decoders continue on the same
// timeline and the numerical null test remains independent of this fade.
class Audition {
    struct Pair {float a,b;};
    static Pair weights(int mode) {
        if(mode==2)return {1.f,-1.f};
        return mode==1?Pair{0.f,1.f}:Pair{1.f,0.f};
    }
    int selected,length,remaining=0;
    Pair current,first{},target{};
public:
    explicit Audition(int sampleRate,int mode):selected(mode),length(std::max(1,sampleRate/200)),current(weights(mode)) {}
    void render(float *left,const float *right,int frames,int channels,int mode,float aGain,float bGain) {
        if(mode!=selected) {
            selected=mode;
            first=current;target=weights(mode);
            remaining=length;
        }
        int i=0;
        for(;remaining && i<frames*channels;--remaining) {
            const float t=float(length-remaining+1)/length;
            const float mix=t*t*(3.f-2.f*t);
            current={std::lerp(first.a,target.a,mix),std::lerp(first.b,target.b,mix)};
            for(int c=0;c<channels;++c,++i)
                left[i]=(left[i]*aGain)*current.a+(right[i]*bGain)*current.b;
        }
        if(mode==2)for(;i<frames*channels;++i)left[i]=left[i]*aGain-right[i]*bGain;
        else if(mode==1)for(;i<frames*channels;++i)left[i]=right[i]*bGain;
        else if(aGain!=1.f)for(;i<frames*channels;++i)left[i]*=aGain;
    }
};
}
