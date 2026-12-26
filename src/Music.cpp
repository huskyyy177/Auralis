#include "Analysis.h"
#include <Eigen/Core>
#include <numeric>
namespace audio {
namespace {
using Chroma=Eigen::Matrix<float,12,1>;
QString keyName(const Chroma &c, bool chord, double *score=nullptr) {
    static const QStringList note{"C","C♯","D","E♭","E","F","F♯","G","A♭","A","B♭","B"};
    if(c.norm()<1.e-6f) return "—";
    static const float profiles[2][12]={
        {6.35f,2.23f,3.48f,2.33f,4.38f,4.09f,2.52f,5.19f,2.39f,3.66f,2.29f,2.88f},
        {6.33f,2.68f,3.52f,5.38f,2.6f,3.53f,2.54f,4.75f,3.98f,2.69f,3.34f,3.17f}};
    float best=-2.f;
    QString result;
    Chroma normalized=c;
    if(!chord) normalized.array()-=normalized.mean();
    if(normalized.norm()<1.e-8f) return "—";
    normalized.normalize();
    for(int root=0;root<12;++root) for(int minor=0;minor<2;++minor) {
        Chroma profile=Chroma::Zero();
        if(chord) {
            profile[root]=1.f; profile[(root+(minor?3:4))%12]=.85f;profile[(root+7)%12]=.9f;
        } else {
            for(int j=0;j<12;++j) profile[(root+j)%12]=profiles[minor][j];
            profile.array()-=profile.mean();
        }
        float similarity=profile.normalized().dot(normalized);
        if(similarity>best) {
            best=similarity;
            result=note[root]+(minor?"m":"");
        }
    }
    if(score) *score=best;
    return (chord?best<.62f:best<.35f)?QString("—"):result;
}

void rhythm(Analysis &d,const MusicFrames &f) {
    const auto &x=f.novelty;
    const int n=int(x.size());
    if(n<8 || f.secondsPerFrame<=0) return;
    const double dt=f.secondsPerFrame;
    Samples y(n);
    const int w=std::max(1,qRound(.085/dt));
    double e=0;
    for(int i=0;i<n;i++) {
        int a=std::max(0,i-w),b=std::min(n,i+w+1);
        double mean=std::accumulate(x.begin()+a,x.begin()+b,0.)/(b-a);
        y[i]=float(std::max(0.,x[i]-mean));
        e+=y[i]*y[i];
    }
    if(e<1e-12) return;
    const double threshold=std::sqrt(e/n)*1.2;
    int last=-9999;
    for(int i=1;i+1<n;++i) if(y[i]>threshold && y[i]>=y[i+1] && y[i]>y[i-1] && (i-last)*dt>.06) {
        if(d.onsets.size()<10000) d.onsets.append(d.begin+i*dt);
        last=i;
    }
    d.stats["onsetCount"]=int(d.onsets.size());
    d.stats["onsetsPerSec"]=d.onsets.size()/std::max(.001,d.end-d.begin);
    if((n-1)*dt<3. || d.onsets.size()<4) return;
    const int lo=std::max(2,int(60./(205.*dt))),hi=std::min(n/3,int(60./(54.*dt)));
    if(hi<=lo) return;
    Samples ac(hi+2);
    double best=.0;
    int chosen=0;
    for(int k=lo-1;k<=hi+1;++k) {
        double c=0;
        for(int i=k;i<n;++i) c+=y[i]*y[i-k];
        ac[k]=float(c/e);
        const double bpm=60./(dt*k),bias=std::exp(-.28*std::pow(std::log2(bpm/116.),2));
        const double s=c/e*(.72+.28*bias);
        if(k>=lo && k<=hi && s>best) {chosen=k;best=s;}
    }
    if(best<.12 || !chosen) return;
    double a=ac[chosen-1],b=ac[chosen],c=ac[chosen+1];
    double lag=chosen+(std::abs(a-2*b+c)>1.e-8?std::clamp(.5*(a-c)/(a-2*b+c),-.5,.5):0.);
    d.stats["bpm"]=60./(dt*lag);
    d.stats["beatConfidence"]=std::clamp(best,0.,1.);
    int phase=0;
    double strength=0;
    for(int i=0;i<chosen;++i) {
        double sum=0;
        for(double t=i;t<n-.5;t+=lag) sum+=y[qRound(t)];
        if(sum>strength) {phase=i;strength=sum;}
    }
    // Snap beats to nearby onsets and follow local tempo gradually.
    double predicted=phase,period=lag,prev=-1;
    const int range=std::max(1,int(.17*lag));
    double minBpm=1e6,maxBpm=0;
    for(int count=0;predicted<n && count<20000;++count) {
        double score=0;
        int pick=-1;
        for(int i=std::max(0,int(predicted)-range);i<=std::min(n-1,int(predicted)+range);++i) {
            double p=y[i]*std::exp(-.5*std::pow((i-predicted)/range,2));
            if(p>score) {score=p;pick=i;}
        }
        double beat=score>threshold*.5?double(pick):predicted;
        if(prev>=0) period=std::clamp(.9*period+.1*(beat-prev),lag*.88,lag*1.12);
        minBpm=std::min(minBpm,60./(dt*period)); maxBpm=std::max(maxBpm,60./(dt*period));
        d.beats.append(d.begin+beat*dt);
        prev=beat; predicted=beat+period;
    }
    d.stats["tempoMin"]=minBpm;d.stats["tempoMax"]=maxBpm;
}
}
void analyzeMusic(Analysis &d,const MusicFrames &f) {
    rhythm(d,f);
    const int n=int(f.chromas.size());
    if(!n) return;
    Eigen::Matrix<float,12,Eigen::Dynamic> x(12,n);
    Chroma total=Chroma::Zero();
    for(int j=0;j<n;++j) {
        x.col(j)=Eigen::Map<const Chroma>(f.chromas[j].data());
        total+=x.col(j);
        if(x.col(j).norm()>1e-8) x.col(j).normalize();
    }
    double confidence=0;
    d.stats["key"]=keyName(total,false,&confidence); d.stats["keyConfidence"]=confidence;
    if(total.maxCoeff()>0) total/=total.maxCoeff();
    d.chroma.assign(total.data(),total.data()+12);
    d.stats["chroma"]=arrayValues(d.chroma);
    QString lastChord;
    int chordStart=0;
    for(int j=0;j<=n;++j) {
        QString current;
        if(j<n) {
            Chroma smooth=x.col(j);
            if(j>0) smooth+=.23f*x.col(j-1);
            if(j+1<n) smooth+=.23f*x.col(j+1);
            current=keyName(smooth,true);
        }
        if(j && lastChord!=current && d.chords.size()<4096)
            d.chords.append(Map{{"from",d.begin+chordStart*f.step},{"to",std::min(d.end,d.begin+j*f.step)},{"label",lastChord}});
        if(current!=lastChord) chordStart=j;
        lastChord=current;
    }
    const int group=std::max(1,(n+383)/384);
    const int m=(n+group-1)/group;
    Eigen::Matrix<float,12,Eigen::Dynamic> compact(12,m);
    for(int j=0;j<m;++j) {
        compact.col(j)=x.middleCols(j*group,std::min(n-j*group,group)).rowwise().mean();
        if(compact.col(j).norm()>1.e-8f) compact.col(j).normalize();
    }
    const Eigen::MatrixXf sim=compact.transpose()*compact;
    d.similarity=QImage(m,m,QImage::Format_Grayscale8);
    for(int i=0;i<m;i++) {
        auto *row=d.similarity.scanLine(i);
        for(int j=0;j<m;++j) row[j]=uchar(std::clamp(qRound(255.*std::pow(std::max(0.f,sim(i,j)),2)),0,255));
    }
    // Novelty at the boundary between neighboring chroma windows.
    int w=std::clamp(qRound(3./(f.step*group)),2,12);
    double bestRepeat=0;int ri=0,rj=0;
    double lastBoundary=d.begin;
    for(int i=w;i<m-w;i++) {
        for(int j=i+2*w;j<m-w;++j) {
            double similarity=sim.block(i,j,w,w).diagonal().mean();
            if(similarity>bestRepeat) {bestRepeat=similarity;ri=i;rj=j;}
        }
        double novelty=.5*(sim.block(i-w,i-w,w,w).mean()+sim.block(i,i,w,w).mean())-sim.block(i-w,i,w,w).mean();
        double sec=d.begin+i*f.step*group;
        if(novelty>.18 && sec-lastBoundary>5. && d.end-sec>2.) {
            d.sections.append(Map{{"time",sec},{"change",novelty}});
            lastBoundary=sec;
        }
    }
    if(bestRepeat>.92) { d.stats["repeatA"]=d.begin+ri*f.step*group; d.stats["repeatB"]=d.begin+rj*f.step*group; d.stats["similarity"]=bestRepeat; }
    d.stats["chordCount"]=d.chords.size();
}
}
