// Independent C++17 example using only the public stream API and the STL.
#include "../auralis_analysis.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

double db(double x){return 20*std::log10(std::max(1.e-9,x));}
struct Point {double time,rms,peak;};
int main(){
    AuralisStream stream{};
    if(!auralis_open(&stream))return 2;
    const auto &h=stream.header;
    const int window=std::max(1,int(std::lround(auralis_parameter(&stream,"windowMs",100)*.001*h.sample_rate)));
    const double threshold=auralis_parameter(&stream,"gateDb",-48);
    std::vector<float> pcm(h.block_frames*h.channels);
    std::vector<Point> timeline;
    uint64_t frames=0,active=0,crossings=0;
    std::vector<float> last(h.channels);
    double sum=0,peak=0,total=0,maxPeak=0,rise=0,previous=-180;
    int count=0,n=0;
    auto close=[&]{
        if(!count)return;
        double level=db(std::sqrt(sum/(h.channels*double(count))));
        if(level>=threshold)active+=count;
        if(previous>-179)rise=std::max(rise,level-previous);
        previous=level;
        total+=sum;maxPeak=std::max(peak,maxPeak);
        timeline.push_back({h.start_seconds+(frames-.5*count)/h.sample_rate,level,db(peak)});
        count=0;sum=peak=0;
    };
    while((n=auralis_next(&stream,pcm.data()))>0) {
        for(int j=0;j<n;++j) {
            for(uint32_t c=0;c<h.channels;++c) {
                double x=pcm[j*h.channels+c];
                if(!std::isfinite(x))return 3;
                if(frames && (last[c]<0)!=(x<0))++crossings;
                last[c]=float(x);
                peak=std::max(peak,std::abs(x));sum+=x*x;
            }
            ++frames;if(++count==window)close();
        }
    }
    if(n<0 || !frames)return 4;
    close();
    const double rms=db(std::sqrt(total/(frames*double(h.channels))));
    printf("{\"protocol\":1,\"metrics\":["
           "{\"name\":\"RMS\",\"value\":%.9g,\"unit\":\"dBFS\"},"
           "{\"name\":\"Peak\",\"value\":%.9g,\"unit\":\"dBFS\"},"
           "{\"name\":\"Crest factor\",\"value\":%.9g,\"unit\":\"dB\"},"
           "{\"name\":\"Active time\",\"value\":%.9g,\"unit\":\"%%\"},"
           "{\"name\":\"Maximum rise\",\"value\":%.9g,\"unit\":\"dB\"},"
           "{\"name\":\"Zero crossings\",\"value\":%.9g,\"unit\":\"/s/ch\"}],"
           "\"label\":\"RMS / Peak\",\"unit\":\"dBFS\",\"series\":[",
           rms,db(maxPeak),db(maxPeak)-rms,100.*active/frames,rise,
           double(crossings)*h.sample_rate/(double(frames)*h.channels));
    const auto step=std::max<size_t>(1,(timeline.size()+2047)/2048);
    for(size_t j=0;j<timeline.size();j+=step) {
        const auto &p=timeline[j];
        printf("%s{\"time\":%.9f,\"value\":%.7f,\"second\":%.7f}",j?",":"",p.time,p.rms,p.peak);
    }
    printf("]}");
    return ferror(stdout)?5:0;
}
