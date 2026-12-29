#include "Analysis.h"
#include "Spatial.h"
#include "Resolution.h"
#include <numeric>
#include <bit>
namespace audio {
namespace {
double percentile(Samples v,double fraction) {
    if(v.empty()) return -180.;
    auto p=v.begin()+qRound((v.size()-1)*fraction);
    std::nth_element(v.begin(),p,v.end()); return *p;
}
// An explicit block-based DR Meter. Use full-precision energies and retain
// only the two largest block peaks, counting equal peaks as separate blocks.
struct DrChannel {
    std::vector<double> energies;
    double sum=0,peak=0,largest=0,second=0;
    void add(double v,double a) {sum+=v*v;peak=std::max(peak,a);}
    void finish(int frames) {
        energies.push_back(2.*sum/frames);
        if(peak>=largest) {second=largest;largest=peak;}
        else second=std::max(second,peak);
        sum=peak=0;
    }
    double measure(Map &row) {
        if(energies.size()<2 || second<=1.e-9)return -180.;
        auto used=(energies.size()+4)/5;
        std::nth_element(energies.begin(),energies.begin()+used,energies.end(),std::greater<double>());
        const double rms=std::sqrt(std::accumulate(energies.begin(),energies.begin()+used,0.)/used);
        if(rms<=1.e-9)return -180.;
        row["drLoudRms"]=db(rms);row["drSecondPeak"]=db(second);
        const double result=20.*std::log10(second/rms);
        row["drMeter"]=result;
        return result;
    }
};
struct Spectrogram {
    Analysis &d;
    Spectrum fft;
    Samples window,mid,previous,mag,L,R,peakMag;
    std::vector<double> powers,leftPower,rightPower,melSum;
    std::vector<int> binRow,melBin,pitchClass;
    Samples melMix;
    MusicFrames music;
    int inWindow=0,frameNumber=0,priorCol=-1,rows=0,cols=0;
    qint64 expected=0;
    double step=0,nyquist=0,fluxSum=0,flatSum=0;
    int validFrames=0,which=0;
    static constexpr int melCount=80;
    explicit Spectrogram(Analysis &data,qint64 target):
        d(data),fft(d.n,integer(d.options,"analysisWindow",0)),window(d.n*2),mid(d.n),previous(d.n/2+1),
        mag(d.n/2+1),L(mag.size()),R(mag.size()),peakMag(mag.size()),powers(mag.size()),
        leftPower(mag.size()),rightPower(mag.size()),melSum(melCount),binRow(mag.size()),
        melBin(mag.size()),pitchClass(mag.size(),-1),melMix(mag.size()),expected(target) {
        which=integer(d.options,"channel",0);
        step=double(d.rate)/d.n; nyquist=.5*d.rate;
        const double seconds=double(target)/d.rate;
        rows=std::clamp(d.n/2,128,768);
        cols=int(std::clamp<qint64>((target+d.hop-1)/d.hop,4,3072));
        d.heat=QImage(cols,rows,QImage::Format_Grayscale8); d.heat.fill(0);
        d.mel=QImage(cols,melCount,QImage::Format_Grayscale8); d.mel.fill(0);
        music.step=std::max(.5,seconds/32768.);
        music.secondsPerFrame=std::max(double(d.hop)/d.rate,seconds/360000.);
        for(int k=0;k<int(mag.size());++k) {
            double f=k*step;
            binRow[k]=std::clamp(rows-1-qRound(std::log1p(f/40.)/std::log1p(nyquist/40.)*(rows-1)),0,rows-1);
            double mel=std::log1p(f/700.)/std::log1p(nyquist/700.)*(melCount+1);
            melBin[k]=int(mel)-1; melMix[k]=float(mel-std::floor(mel));
            if(f>=45 && f<5000.) pitchClass[k]=(qRound(69.+12.*std::log2(f/440.))+1200)%12;
        }
    }
    void append(float l,float r) {
        window[2*inWindow]=l;window[2*inWindow+1]=r;
        if(++inWindow==d.n) {
            measure();
            inWindow-=d.hop;
            std::memmove(window.data(),window.data()+d.hop*2,size_t(inWindow)*2*sizeof(float));
        }
    }
    void finalize() {
        if(!frameNumber || inWindow>d.n-d.hop) {
            std::fill(window.begin()+2*inWindow,window.end(),0.f); measure();
        }
        commitColumn();
        if(priorCol>=0 && priorCol+1<cols) {
            if(expected>d.frames+d.n && priorCol>0) {
                d.heat=d.heat.copy(0,0,priorCol+1,rows); d.mel=d.mel.copy(0,0,priorCol+1,melCount);
            } else for(int x=priorCol+1;x<cols;++x) {
                for(int y=0;y<rows;y++) d.heat.scanLine(y)[x]=d.heat.scanLine(y)[priorCol];
                for(int y=0;y<melCount;y++) d.mel.scanLine(y)[x]=d.mel.scanLine(y)[priorCol];
            }
        }
        double total=0,centroid=0,peakPower=0;
        int n=int(mag.size()),maxK=0;
        d.left.resize(n);d.right.resize(n);d.spectrum.resize(n);d.psd.resize(n);
        d.bandIntegral.assign(n+1,0.);
        for(int i=0;i<n;i++) {
            double p=powers[i]/frameNumber;
            if(i && p>peakPower) {peakPower=p;maxK=i;}
            total+=p; centroid+=p*step*i;
            d.left[i]=db(std::sqrt(leftPower[i]/frameNumber)); d.right[i]=db(std::sqrt(rightPower[i]/frameNumber));
            const double binEnergy=p/((i==0||i==n-1?1.:2.)*fft.noiseBandwidth);
            d.spectrum[i]=db(std::sqrt(p));d.psd[i]=db(std::sqrt(binEnergy/step));
            d.bandIntegral[i+1]=d.bandIntegral[i]+binEnergy;
        }
        centroid/=std::max(1e-25,total);
        double spread=0,roll85=0,roll95=0,roll99=0,acc=0;
        int top=0; double edge=0;
        d.bands.assign(10,0);
        for(int i=0;i<n;++i) {
            double f=i*step,p=powers[i]/frameNumber;
            if(acc<.85*total) roll85=f;
            if(acc<.95*total) roll95=f;
            if(acc<.995*total) roll99=f;
            spread+=p*(f-centroid)*(f-centroid);
            acc+=p;
            if(p>peakPower*1.e-7 && p>1.e-12) top=i;
            if(f>=16000) edge+=p;
            int band=int(std::floor(std::log2(std::max(1.,f)/22.27)));
            d.bands[std::clamp(band,0,9)]+=float(p);
        }
        for(auto &v:d.bands) v=db(std::sqrt(v/(2*fft.noiseBandwidth)));
        Samples mfcc(13);
        for(int i=0;i<13;++i) {
            double sum=0.;
            for(int j=0;j<melCount;++j) sum+=std::log(std::max(1e-14,melSum[j]/frameNumber))*std::cos(pi*i*(j+.5)/melCount);
            mfcc[i]=float(sum*std::sqrt((i?2.:1.)/melCount));
        }
        d.mfcc=mfcc;
        auto &s=d.stats;
        s["centroid"]=centroid; s["bandwidth"]=std::sqrt(spread/std::max(1.e-25,total));
        s["rolloff"]=roll85;s["roll95"]=roll95;s["roll995"]=roll99;
        s["flatness"]=flatSum/std::max(1,validFrames);s["spectralFlux"]=fluxSum/std::max(1,validFrames);
        s["dominant"]=maxK*step; s["highEdge"]=top*step;
        s["highRatio"]=db(std::sqrt(edge/std::max(1.e-25,total)));
        d.selectBand(number(d.options,"low"),number(d.options,"high"));
        s["binHz"]=step; s["hopMs"]=1000.*d.hop/d.rate; s["windows"]=frameNumber;
        s["bands"]=arrayValues(d.bands); s["mfcc"]=arrayValues(d.mfcc);
        // A bandwidth edge can be musical or intentional. Only flag a sharp,
        // sustained edge with measurable broadband signal below it.
        double candidate=0;
        if(d.end-d.begin>=4. && total>1.e-9 && nyquist>18000) {
            const int radius=std::max(3,qRound(600/step));
            for(int k=int(12500/step);k<n-radius && k>radius;k+=std::max(1,radius/4)) {
                double before=0,after=0;
                for(int j=0;j<radius;j++) {before+=powers[k-j-1];after+=powers[k+j];}
                if(before>peakPower*frameNumber*.00005 && after<before*.0005 && top*step<(k+radius)*step) {
                    candidate=k*step;break;
                }
            }
        }
        s["cutoff"]=candidate;
        s["suspectLossy"]=candidate>=13000 && candidate<20100 && candidate<nyquist*.9 &&
            QStringList{"FLAC","ALAC","APE","WAV","WV","AIFF","AIF","WAVPACK"}.contains(str(d.track,"format"));
        s["suspectUpsample"]=!integer(d.track,"dsdRate") && d.rate>=80000 && top>0 && top*step<nyquist*.62 && candidate>0;
        // Inverse transforms of the mean power and log-magnitude spectra.
        Bins v(n);
        for(int i=0;i<n;++i) v[i]={float(powers[i]/frameNumber),0};
        d.autocorr.resize(d.n);fft.fft.inverse(v.data(),d.autocorr.data());
        double zero=std::max(1e-20,double(d.autocorr[0]));
        d.autocorr.resize(d.n/2);for(auto &x:d.autocorr)x=float(x/zero);
        for(int i=0;i<n;++i) v[i]={float(std::log(std::max(1.e-12,std::sqrt(powers[i]/frameNumber)))),0};
        d.cepstrum.resize(d.n);fft.fft.inverse(v.data(),d.cepstrum.data());
        d.cepstrum.resize(d.n/2); d.cepstrum[0]=0;
        analyzeMusic(d,music);
    }
    void commitColumn() {
        if(priorCol<0) return;
        auto encode=[](double v){return uchar(std::clamp(qRound((db(v)+144.)*255./144.),0,255));};
        int prev=rows-1;
        uchar value=0;
        for(int k=0;k<int(peakMag.size());++k) {
            int y=binRow[k]; auto current=encode(peakMag[k]);
            if(y<prev) {
                for(int j=prev-1;j>y;--j) d.heat.scanLine(j)[priorCol]=uchar(value+(current-value)*double(prev-j)/(prev-y));
                prev=y; value=0;
            }
            value=std::max(value,current);
            d.heat.scanLine(y)[priorCol]=value;
        }
        std::fill(peakMag.begin(),peakMag.end(),0);
    }
    void measure() {
        const double sec=double(frameNumber)*d.hop/d.rate;
        int col=int(std::min<qint64>(cols-1,qint64(frameNumber)*d.hop*cols/std::max<qint64>(1,expected)));
        if(col!=priorCol) {commitColumn();priorCol=col;}
        fft.measure(window.data(),2); L=fft.values;
        fft.measure(window.data()+1,2);R=fft.values;
        if(which==3 || which==4) fft.measureStereo(window.data(),which);
        double total=0,center=0,logSum=0,novelty=0,ampSum=0;
        std::array<double,melCount> mel{};
        int group=std::min(32767,int(sec/music.step));
        if(group>=int(music.chromas.size())) music.chromas.resize(group+1);
        auto &chroma=music.chromas[group];
        for(int k=0;k<int(mag.size());k++) {
            double a=L[k]*L[k],b=R[k]*R[k];
            leftPower[k]+=a; rightPower[k]+=b;
            double e=which==1?a:which==2?b:which==3||which==4?fft.values[k]*fft.values[k]:.5*(a+b);
            powers[k]+=e; mag[k]=float(std::sqrt(e));
            peakMag[k]=std::max(peakMag[k],mag[k]); total+=e;
            double f=k*step;center+=e*f; logSum+=std::log(e+1e-20);
            novelty+=std::max(0.f,mag[k]-previous[k]);ampSum+=mag[k];
            const int m=melBin[k];
            if(m>=0 && m<melCount) mel[m]+=e*(1.-melMix[k]);
            if(m+1>=0 && m+1<melCount) mel[m+1]+=e*melMix[k];
        }
        for(int k=1;k+1<int(mag.size());++k) {
            auto pc=pitchClass[k];
            if(pc>=0 && mag[k]>=mag[k+1] && mag[k]>mag[k-1] && mag[k]>1e-6f) chroma[pc]+=mag[k];
        }
        if(total>1.e-12) {
            ++validFrames;
            flatSum+=std::exp(logSum/mag.size())*mag.size()/total;
            fluxSum+=novelty/std::max(1.e-12,ampSum);
        }
        int onsetIndex=std::min(359999,qRound(sec/music.secondsPerFrame));
        if(onsetIndex>=int(music.novelty.size())) music.novelty.resize(onsetIndex+1);
        music.novelty[onsetIndex]+=float(novelty);
        previous=mag;
        if(d.centroid.size()<100000) {
            d.centroid.push_back(float(center/std::max(1e-20,total)));
            d.flux.push_back(float(novelty));
        }
        for(int j=0;j<melCount;j++) {
            auto *row=d.mel.scanLine(melCount-1-j);
            row[col]=std::max(row[col],uchar(std::clamp(qRound((db(std::sqrt(mel[j]/fft.noiseBandwidth))+144.)*255./144.),0,255)));
            melSum[j]+=mel[j];
        }
        ++frameNumber;
    }
};
}

Report analyze(const Map &track,const Map &settings,const JobPtr &job) {
    auto out=std::make_shared<Analysis>();
    auto &d=*out;d.track=track;d.options=settings;
    if(isLive(track) || track.isEmpty()) { d.error="Local source required"; return out; }
    d.begin=std::max(0.,number(settings,"begin"));
    const double end=number(settings,"end");
    bool region=end>d.begin;
    d.options["selection"]=region || d.begin>0;
    int channels=std::clamp(integer(track,"channels",2),2,24);
    if(integer(track,"channels")>24) {d.error="More than 24 channels";return out;}
    int mode=integer(settings,"channel",0);
    if(mode<0 || mode>4) mode=0;
    Reader source;
    auto original=track;original["preserveChannels"]=true;
    if(!source.open(original,0,d.begin,[job]{return job->stop();},channels)) {d.error=source.error();return out;}
    d.rate=source.rate();
    qint64 expected=std::max<qint64>(1,qRound64(((region?end:number(track,"duration",180))-d.begin)*d.rate));
    if(!region && expected<2) expected=d.rate*180LL;
    qint64 remain=region?expected:std::numeric_limits<qint64>::max();
    d.n=fftSize(integer(settings,"analysisFft",4096));
    d.hop=d.n/std::clamp(integer(settings,"overlap",4),1,8);
    d.stride=std::max<qint64>(1,(expected+65535)/65536);
    d.wave.reserve(65536); d.histogram.resize(257);
    const bool mono=integer(track,"channels")==1;
    const int measured=mode?1:(mono?1:channels);
    std::unique_ptr<SpatialAnalysis> spatial;
    if(measured>=2)spatial=std::make_unique<SpatialAnalysis>(measured,d.rate,track,expected,d.begin,flag(settings,"ambix"));
    Loudness meter(d.rate,measured,false,true,str(track,"layout"));
    std::array<DrChannel,24> dr;
    int drFrame=0;
    double minPsr=1.e6,maxPsr=-180.,minPsrTime=0;
    int psrCount=0;
    Spectrogram spec(d,expected);
    ResolutionBank resolution(d,expected,mode,!mono);
    double chunkL=0.,chunkR=0.,chunkLR=0.;
    qint64 count=0,clipCount=0,clipStart=-1,clipLongest=0,firstSound=-1,lastSound=-1,silentStart=-1;
    qint64 peakAt=0;
    double peak=0,sum2=0,lmax=0,rmax=0,l2=0,r2=0,lr=0,dcL=0,dcR=0,blockEnergy=0,blockPeak=0;
    double highestM=-180.,highestS=-180.;
    int chunk=(d.rate+5)/10,chunkFrames=0;
    const double sil=amp(bounded(settings,"silentDb",-60,-100,-20));
    const double clipLimit=1.-std::ldexp(1.,-std::clamp(integer(track,"bits",24)-1,14,30));
    uint32_t nonzero=0;
    Samples pcm(8192*channels),one(8192),partial;
    std::array<double,24> channelSquares{},channelSums{},channelMax{};
    std::array<qint64,24> channelClips{};
    Samples firstL,firstR,activeRms;
    int maxFirst=std::min(262144,d.rate*3);
    bool keepExact=expected<262145;
    int chBlocks=0;
    const int substep=std::max(1,int(expected/std::max(1,d.rate/10)/72000));
    auto closeClips=[&] {
        if(clipStart<0) return;
        clipLongest=std::max(clipLongest,count-clipStart);
        if(d.clips.size()<1024) d.clips.append(Map{{"from",d.begin+double(clipStart)/d.rate},{"to",d.begin+double(count)/d.rate},{"samples",count-clipStart}});
        clipStart=-1;
    };
    auto closeSilence=[&] {
        if(silentStart<0) return;
        if(count-silentStart>=.2*d.rate && d.silence.size()<4096)
            d.silence.append(Map{{"from",d.begin+double(silentStart)/d.rate},{"to",d.begin+double(count)/d.rate}});
        silentStart=-1;
    };
    auto finishChunk=[&]() {
        if(chunkFrames==0) return;
        double r=std::sqrt(blockEnergy/(chunkFrames*measured));
        double m=meter.momentary(),s=meter.shortTerm();
        highestM=std::max(highestM,m);highestS=std::max(highestS,s);
        const auto ratio=chunkFrames==chunk?meter.psr():-180.;
        if(ratio>-175.) {
            if(ratio<minPsr){minPsr=ratio;minPsrTime=d.begin+double(count)/d.rate;}
            maxPsr=std::max(maxPsr,ratio);
            ++psrCount;
        }
        if(r>sil && activeRms.size()<500000) activeRms.push_back(db(r));
        if(chBlocks%substep==0) {
            d.psr.push_back(float(ratio));d.rms.push_back(db(r)); d.peak.push_back(db(blockPeak)); d.moment.push_back(float(m)); d.shortTerm.push_back(float(s));
            d.pitch.push_back(float(pitchOf(partial.data(),int(partial.size()),d.rate)));
            if(!mono) {
                d.stereoCorr.push_back(float(chunkL*chunkR>1.e-24?std::clamp(chunkLR/std::sqrt(chunkL*chunkR),-1.,1.):0.));
                const auto mid=std::sqrt(std::max(0.,chunkL+chunkR+2*chunkLR));
                const auto side=std::sqrt(std::max(0.,chunkL+chunkR-2*chunkLR));
                d.stereoWidth.push_back(float(200.*std::atan2(side,mid)/pi));
            }
        }
        chunkL=chunkR=chunkLR=0.;
        partial.clear(); chunkFrames=0;blockPeak=blockEnergy=0;++chBlocks;
        chunk=int(((qint64(chBlocks)+1)*d.rate+5)/10-(qint64(chBlocks)*d.rate+5)/10);
    };
    while(remain>0 && !job->checkpoint()) {
        int got=source.read(pcm.data(),int(std::min<qint64>({8192,remain,chunk-chunkFrames})));
        if(got<=0) break;
        resolution.feed(pcm.data(),got,channels);
        if(spatial)spatial->feed(pcm.data(),got);
        for(int i=0;i<got;++i) {
            auto *p=pcm.data()+i*channels;
            float l=p[0],r=p[1];
            double chosen=sampleChannel(l,r,mode);
            if(mode || mono) one[i]=float(chosen);
            if(int(firstL.size())<maxFirst) {firstL.push_back(l);firstR.push_back(r);}
            if(keepExact) {
                if(count<262144) {d.exact.push_back(l);d.exact.push_back(r);}
                else {keepExact=false;d.exact.clear();}
            }
            if(count%d.stride==0) {
                if(d.wave.size()>=131072) {
                    for(size_t j=0;j<d.wave.size()/2;j++) {
                        auto pair=d.wave[2*j];pair.add(d.wave[2*j+1]);d.wave[j]=pair;
                    }
                    d.wave.resize(d.wave.size()/2);d.stride*=2;
                }
                d.wave.emplace_back();
            }
            d.wave.back().add(l,r);
            lmax=std::max(lmax,std::abs(double(l)));rmax=std::max(rmax,std::abs(double(r)));
            chunkL+=double(l)*l;chunkR+=double(r)*r;chunkLR+=double(l)*r;
            dcL+=l;dcR+=r;l2+=double(l)*l;r2+=double(r)*r;lr+=double(l)*r;
            bool clipped=false,audible=false;
            for(int c=0;c<measured;c++) {
                double v=mode?chosen:p[c],x=std::abs(v);
                dr[c].add(v,x);
                channelSquares[c]+=v*v; channelSums[c]+=v; channelMax[c]=std::max(channelMax[c],x);
                if(x>peak){peak=x;peakAt=count;}blockPeak=std::max(blockPeak,x);
                sum2+=v*v;blockEnergy+=v*v;
                if(x>=clipLimit) { ++clipCount;++channelClips[c];clipped=true; }
                audible|=x>=sil;
                ++d.histogram[std::clamp(qRound(v*128)+128,0,256)];
                if(x<=1.) nonzero|=uint32_t(std::llround(x*8388608.));
            }
            if(++drFrame==3*d.rate) {
                for(int c=0;c<measured;++c)dr[c].finish(drFrame);
                drFrame=0;
            }
            if(clipped) {if(clipStart<0) clipStart=count;} else closeClips();
            if(audible) {
                if(firstSound<0) firstSound=count;
                lastSound=count; closeSilence();
            } else if(silentStart<0) silentStart=count;
            partial.push_back(float(chosen));
            spec.append(l,r); ++count;
        }
        meter.add(measured==1?one.data():pcm.data(),got);
        chunkFrames+=got;
        if(chunkFrames>=chunk) finishChunk();
        remain-=got;
        job->percent=int(std::min<qint64>(96,count*96/expected));
    }
    if(job->stop()) { d.error="Cancelled"; return out; }
    if(!source.error().isEmpty()) { d.error=source.error(); return out; }
    if(!count) {d.error="No samples in range";return out;}
    finishChunk();closeSilence();closeClips();
    d.frames=count; d.end=d.begin+double(count)/d.rate;
    double rms=std::sqrt(sum2/(count*measured)),rmsL=std::sqrt(l2/count),rmsR=std::sqrt(r2/count);
    double corr=l2*r2>1.e-28?std::clamp(lr/std::sqrt(l2*r2),-1.,1.):0.;
    double mid=std::max(0.,(l2+r2+2*lr)/count/4),side=std::max(0.,(l2+r2-2*lr)/count/4);
    double p10=percentile(activeRms,.1),p95=percentile(activeRms,.95);
    highestM=std::max(highestM,meter.maximumMomentary());
    const auto integrated=meter.integrated();
    const auto lra=meter.range();
    meter.drainTruePeak();
    auto &s=d.stats;
    s={{"rate",d.rate},{"channels",measured},{"frames",count},{"length",double(count)/d.rate},{"begin",d.begin},{"end",d.end},
       {"lufs",integrated},{"maxShort",highestS},{"maxMoment",highestM},{"truePeak",meter.truePeak()},{"peakTime",d.begin+double(peakAt)/d.rate},
       {"truePeakFrom",d.begin+meter.peakFrom()},{"truePeakTo",d.begin+meter.peakTo()},
       {"peak",db(peak)},{"peakL",db(lmax)},{"peakR",db(rmax)},{"rms",db(rms)},{"rmsL",db(rmsL)},{"rmsR",db(rmsR)},
       {"mid",db(std::sqrt(mid))},{"side",db(std::sqrt(side))},{"width",200.*std::atan2(std::sqrt(side),std::sqrt(mid))/pi},
       {"crest",peak>0?db(peak)-db(rms):-180.},{"noiseFloor",percentile(activeRms,.05)},{"balance",db(rmsR)-db(rmsL)},
       {"correlation",corr},{"dcL",dcL/count},{"dcR",dcR/count},{"clips",clipCount},{"longestClip",clipLongest},
       {"leading",double(firstSound<0?count:firstSound)/d.rate},{"trailing",double(count-1-lastSound)/d.rate},
       {"silentRegions",d.silence.size()},{"decodeErrors",source.decodeErrors()},
       {"quantBits",nonzero?std::clamp(24-std::countr_zero(nonzero),1,24):0},
       {"fft",d.n},{"hop",d.hop},{"rmsHop",substep*.1},{"mode",mode}};
    if(integer(d.track,"dsdRate")) {
        s["dsdLowpass"]=integer(d.track,"dsdLowpass",40000);
        s["dsdGain"]=number(d.track,"dsdGain");
    }
    if(!activeRms.empty()) {
        s["rmsPercentileRange"]=p95-p10;s["rmsP10"]=p10;s["rmsP95"]=p95;
        s["rmsActiveBlocks"]=qlonglong(activeRms.size());
    }
    if(count>=3LL*d.rate && integrated>-175.)s["lra"]=lra;
    if(psrCount) {
        s["psr"]=minPsr;s["psrMax"]=maxPsr;s["psrMinEnd"]=minPsrTime;s["psrWindows"]=psrCount;
    }
    List channelInfo;
    double drSum=0;int drCount=0;
    for(int c=0;c<measured;++c) {
        Map ch{{"channel",c+1},{"rms",db(std::sqrt(channelSquares[c]/count))},
            {"peak",db(channelMax[c])},{"truePeak",meter.truePeak(c)},{"dc",channelSums[c]/count},{"clips",channelClips[c]}};
        auto value=dr[c].measure(ch);
        if(value>-175.) {drSum+=value;++drCount;}
        channelInfo.append(ch);
    }
    s["drBlocks"]=int(dr[0].energies.size());
    s["drMethod"]="Auralis 3s / top 20% / second peak / sine RMS v1";
    if(drCount) {s["drMeter"]=drSum/drCount;s["drChannels"]=drCount;}
    if(spatial) {
        d.spatial=spatial->finish();
        const auto placement=d.spatial.value("speakerChannels").toList();
        for(int i=0;i<placement.size() && i<channelInfo.size();++i) {
            auto channel=channelInfo[i].toMap();channel["name"]=placement[i].toMap()["name"];channelInfo[i]=channel;
        }
    }
    s["channelInfo"]=channelInfo;
    if(firstL.size()>8) {
        int lag=0;
        double score=correlateLag(firstL,firstR,std::min(d.rate/20,int(firstL.size()/2)),lag);
        s["delaySamples"]=lag;s["delayMs"]=1000.*lag/d.rate;s["crossPeak"]=score;
        int size=std::min(d.n,int(firstL.size()/2)),n=fftSize(size);
        int length=std::min(size,n);
        Fourier cross(n*2);
        Samples a(n*2,0.f),b(n*2,0.f);
        Bins A(n+1),B(n+1);
        std::copy_n(firstL.begin(),length,a.begin());std::copy_n(firstR.begin(),length,b.begin());
        double scale=std::sqrt(std::inner_product(a.begin(),a.end(),a.begin(),0.)*std::inner_product(b.begin(),b.end(),b.begin(),0.));
        cross.forward(a.data(),A.data());cross.forward(b.data(),B.data());
        for(int j=0;j<=n;++j) A[j]=std::conj(A[j])*B[j];
        cross.inverse(A.data(),a.data());int half=length/2;
        for(int k=-half;k<=half;++k) d.crosscorr.push_back(float(a[(k+n*2)%(n*2)]/std::max(scale,1e-20)));
    }
    job->percent=97;
    spec.finalize();d.pyramid();resolution.finish();
    s["dualMono"]=!mono && corr>.99995 && std::abs(db(rmsR)-db(rmsL))<.1;
    s["phaseWarning"]=corr<-.6;s["compressed"]=number(s,"crest")<7 && number(s,"lufs")>-14;
    s["dcWarning"]=std::max(std::abs(dcL/count),std::abs(dcR/count))>.001;
    s["imbalance"]=std::abs(number(s,"balance"))>3.;
    if(integrated>-175.)s["plr"]=meter.truePeak()-integrated;
    diagnose(d);
    job->percent=100;
    return out;
}
void Analysis::selectBand(double low,double high) {
    if(bandIntegral.size()!=size_t(n/2+2) || rate<=0)return;
    options["low"]=low;options["high"]=high;
    const double nyquist=rate*.5;
    high=high>0?std::min(high,nyquist):nyquist;
    low=std::max(0.,low);
    if(low>=high){low=0;high=nyquist;}
    // Fractional edge bins. DC and Nyquist have half the bandwidth of
    // interior bins. Interior energy comes from the integrated Welch PSD.
    auto integral=[this](double hz) {
        const double f=hz*n/rate;
        const int k=std::clamp(qRound(f),0,n/2);
        double u=k==0?2*f:k==n/2?1.+2*(f-k):.5+f-k;
        return std::lerp(bandIntegral[k],bandIntegral[k+1],std::clamp(u,0.,1.));
    };
    const double energy=std::max(0.,integral(high)-integral(low));
    stats["low"]=low;stats["high"]=high;
    stats["bandDb"]=db(std::sqrt(energy));
    stats["bandShare"]=100.*energy/std::max(1.e-25,bandIntegral.back());
}
void Analysis::pyramid() {
    mip.clear();mip.reserve(16);
    const Waveform *p=&wave;
    while(p->size()>1024) {
        Waveform levels;levels.reserve((p->size()+1)/2);
        for(size_t j=0;j<p->size();j+=2) { auto a=(*p)[j]; if(j+1<p->size()) a.add((*p)[j+1]); levels.push_back(a); }
        mip.push_back(std::move(levels));p=&mip.back();
    }
}
Map Analysis::summary() const {
    return {{"title",track.value("title")},{"path",track.value("path")},{"format",track.value("format")},{"bits",track.value("bits")},
     {"track",track},{"options",options},{"metrics",stats},{"spatialAnalysis",spatial},{"silence",silence},{"clipping",clips},{"beats",beats},
     {"diagnostics",diagnostics},{"phaseBins",arrayValues(phaseBins)},{"stereoCorr",arrayValues(stereoCorr)},{"stereoWidth",arrayValues(stereoWidth)},
     {"bass",arrayValues(bass)},{"midrange",arrayValues(midrange)},{"treble",arrayValues(treble)},{"flatnessHistory",arrayValues(flatnessHistory)},
     {"chords",chords},{"sections",sections},{"onsets",onsets},{"rms",arrayValues(rms)},{"psr",arrayValues(psr)},{"pitch",arrayValues(pitch)}};
}
}
