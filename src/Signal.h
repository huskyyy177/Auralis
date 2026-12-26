#pragma once
#include "Audio.h"

namespace audio {
class Generator {
    int kind=0, rate=48000, route=0;
    double a=997, b=19000, gain=.1, phase=0, length=30, period=1;
    qint64 pos=0;
    struct Noise {
        uint32_t state;
        double pink[4]{}, brown=0;
        double white() {
            state=1664525u*state+1013904223u;
            return state * (2./4294967296.) - 1.;
        }
        double colored(double x) {
            pink[0]=.99886*pink[0]+.0555179*x;
            pink[1]=.98000*pink[1]+.213327*x;
            pink[2]=.88000*pink[2]+.62*x;
            pink[3]=.50000*pink[3]+.9*x;
            return (pink[0]+pink[1]+pink[2]+pink[3]+.42*x)*.135;
        }
        double nextBrown(double x) { brown=.996*brown+.045*x; return std::clamp(brown,-1.,1.); }
    } l{7123}, r{18101};
    uint32_t mls=1;
    double sweep(double t, bool log) const {
        const double k=std::log(b/a)/length;
        if(log && std::abs(k)>1e-10) return tau*a*std::expm1(k*t)/k;
        return tau*t*(a+.5*(b-a)*t/length);
    }
    static double chirp(double t, double start, double end, double seconds) {
        double k=std::log(end/start)/seconds;
        return std::sin(tau*start*std::expm1(t*k)/k);
    }
    void reference(double t, double &left, double &right) {
        // Deterministic instrument check: correlated band noise, gated probes,
        // independent side noise, and two logarithmic chirps. No stored music.
        double u=std::fmod(t,8.), v=std::fmod(t,3.2);
        double env=.64+.2*std::sin(2.3*t)+.13*std::sin(.82*t+1);
        double pulse=std::exp(-7.0*std::fmod(t,.8));
        double mid=.55*l.colored(l.white())*env, side=.25*r.colored(r.white())*(.45+.5*env);
        double base=.23*std::sin(tau*79*t)+.115*std::sin(tau*167*t)+.075*std::cos(tau*326*t);
        base+=.16*std::sin(tau*997*t)*(.5+.4*std::cos(2.1*t));
        base+=.055*std::sin(tau*2710*t+.35*std::sin(3.1*t))+.027*std::cos(tau*6240*t);
        double click=pulse*(.18*std::cos(tau*t*54)+.16*l.white());
        double f1=.15*chirp(u,105,16500,8)*std::sin(pi*u/8.);
        double f2=.08*chirp(v,12600,320,3.2)*std::sin(pi*v/3.2);
        mid+=base*env+click+f1+.6*f2;
        side+=.055*std::sin(tau*237*t)+.55*f2-.24*f1;
        left=mid+side; right=mid-side;
    }
    double sample(double t, double ph) const {
        double p=t*a+ph/tau;
        double x=p-std::floor(p);
        switch(kind) {
        case 1: return std::sin(tau*x);
        case 2: return x<.5 ? 1. : -1.;
        case 3: return 1-4*std::abs(x-.5);
        case 4: return 2*x-1;
        case 8: case 9: return std::sin(sweep(t,kind==9)+ph);
        case 10:return .5*(std::sin(tau*x)+std::sin(tau*b*t+ph));
        case 11:return pos==0 ? 1 : 0;
        case 12:return pos % std::max<qint64>(1,qRound64(period*rate))==0 ? 1 : 0;
        case 14:{
            double y=0;
            constexpr double freqs[]={31.5,63,125,250,500,1000,2000,4000,8000,16000};
            for(int i=0;i<10;++i) if(freqs[i]<.49*rate)
                y+=.1*std::sin(tau*freqs[i]*t+ph+pi*i*(i-1)/10.);
            return y;
        }
        default:return 0;
        }
    }
public:
    void configure(const Map &p, int hz, qint64 start) {
        rate=hz; kind=integer(p,"kind"); route=integer(p,"route");
        a=bounded(p,"freq",997,.01,rate*.49); b=bounded(p,"end",18000,.01,rate*.49);
        phase=bounded(p,"phase",0,-180,180)*pi/180.;
        period=bounded(p,"period",1,.001,3600);
        length=bounded(p,"seconds",32,.01,3600);
        gain=amp(bounded(p,"level",-18,-120,0));
        pos=start;
        l=Noise{7123}; r=Noise{18101}; mls=1;
        // Jump the LCG to just before the requested sample, then warm up the IIRs.
        auto jump=[](uint32_t n, uint32_t &state) {
            uint32_t fac=1664525u, b=1013904223u;
            while(n) { if(n&1) state=fac*state+b; b=b*(fac+1u); fac*=fac; n>>=1; }
        };
        const qint64 warm=std::min<qint64>(pos,16384);
        if(kind==0 || (kind>=5 && kind<=7)) {
            jump(uint32_t((pos-warm)*(kind==0?2:1)),l.state); jump(uint32_t(pos-warm),r.state);
            for(qint64 i=0;i<warm;++i) {
                auto x=l.white(), y=r.white(); l.colored(x); r.colored(y);
                l.nextBrown(x); r.nextBrown(y); if(kind==0) l.white();
            }
        }
        if(kind==13) for(int i=0;i<pos%65535;++i) mls=(mls>>1)^((mls&1u)?0xb400u:0u);
    }
    void render(float *out,int frames,int channels) {
        for(int i=0;i<frames;++i,++pos) {
            double t=double(pos)/rate,x=0,y=0;
            if(kind==0) reference(t,x,y);
            else if(kind>=5 && kind<=7) {
                x=l.white(); y=r.white();
                if(kind==6) { x=l.colored(x); y=r.colored(y); }
                if(kind==7) { x=l.nextBrown(x); y=r.nextBrown(y); }
                if(route!=4) y=x;
            } else if(kind==13) {
                x=y=(mls&1u)?1.:-1.; mls=(mls>>1)^((mls&1u)?0xb400u:0u);
            } else { x=sample(t,0); y=phase==0 ? x : sample(t,phase); }
            if(route==1) y=0;
            if(route==2) x=0;
            if(route==3) y=-y;
            out[i*channels]=float(gain*std::clamp(x,-1.,1.));
            if(channels>1) out[i*channels+1]=float(gain*std::clamp(y,-1.,1.));
            for(int c=2;c<channels;c++) out[i*channels+c]=0;
        }
    }
};
}
