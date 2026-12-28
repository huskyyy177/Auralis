// Test-only delay, one instance per worker. Exposes stereo and 5.1 buses.
#include <clap/entry.h>
#include <clap/factory/plugin-factory.h>
#include <clap/ext/audio-ports.h>
#include <clap/ext/audio-ports-config.h>
#include <clap/ext/latency.h>
#include <clap/ext/state.h>
#include <clap/ext/params.h>
#include <cstring>
#include <algorithm>
#include <cstdlib>
namespace {
using P=const clap_plugin_t*;
constexpr unsigned delay=37;
struct Echo {
    float buffer[6][64]{};
    double gain=.5;
    unsigned at=0,channels=2,latency=delay;
    const clap_host_t *host=nullptr;
};
Echo data;
bool yes(P){return true;}
void noop(P){}
const clap_plugin_descriptor_t desc{CLAP_VERSION,"app.auralis.test","Delay 37","Auralis","","","","1","Delay",nullptr};
clap_process_status run(P,const clap_process_t *p){
    for(unsigned i=0;i<p->in_events->size(p->in_events);++i) {
        auto *e=reinterpret_cast<const clap_event_param_value_t*>(p->in_events->get(p->in_events,i));
        if(e->param_id==18)data.gain=e->value;
    }
    if(p->audio_inputs[0].channel_count!=data.channels)return CLAP_PROCESS_ERROR;
    // Two exact parameter values are reserved for the QA worker only.
    if(data.gain==.03125)std::_Exit(42);
    if(data.gain==.71875 && data.latency==delay) {
        data.latency=53;
        auto *e=static_cast<const clap_host_latency_t*>(data.host->get_extension(data.host,CLAP_EXT_LATENCY));
        if(e)e->changed(data.host);
    }
    for(unsigned i=0;i<p->frames_count;++i) {
        for(unsigned c=0;c<data.channels;++c) {
            auto &d=data.buffer[c][data.at];
            p->audio_outputs[0].data32[c][i]=d;
            d=float(p->audio_inputs[0].data32[c][i]*data.gain);
        }
        data.at=(data.at+1)%data.latency;
    }
    return CLAP_PROCESS_CONTINUE;
}
const clap_plugin_latency_t latency{[](P){return data.latency;}};
const clap_plugin_state_t state{
    [](P,const clap_ostream_t *s){return s->write(s,&data.gain,8)==8;},
    [](P,const clap_istream_t *s){return s->read(s,&data.gain,8)==8;}
};
const clap_plugin_audio_ports_t ports{
    [](P,bool){return 1u;},
    [](P,uint32_t i,bool,clap_audio_port_info_t *r){r->channel_count=data.channels;r->flags=CLAP_AUDIO_PORT_IS_MAIN;return !i;}
};
const clap_plugin_audio_ports_config_t config{
    [](P){return 2u;},
    [](P,uint32_t i,clap_audio_ports_config_t *r){r->id=i;r->main_input_channel_count=r->main_output_channel_count=i?6:2;return i<=1;},
    [](P,clap_id id){data.channels=id?6:2;return id<=1;}
};
const clap_plugin_params_t parameters{
    [](P){return 1u;},
    [](P,uint32_t i,clap_param_info_t *r){r->id=18;strcpy_s(r->name,"Level");r->max_value=1;r->default_value=.5;return !i;},
    [](P,clap_id,double *v){*v=data.gain;return true;},nullptr,nullptr,nullptr
};
const void *extension(P,const char *name) {
    if(!std::strcmp(name,CLAP_EXT_LATENCY))return &latency;
    if(!std::strcmp(name,CLAP_EXT_STATE))return &state;
    if(!std::strcmp(name,CLAP_EXT_AUDIO_PORTS))return &ports;
    if(!std::strcmp(name,CLAP_EXT_AUDIO_PORTS_CONFIG))return &config;
    if(!std::strcmp(name,CLAP_EXT_PARAMS))return &parameters;
    return nullptr;
}
const clap_plugin_t plugin{&desc,nullptr,yes,noop,[](P,double,uint32_t,uint32_t){return true;},noop,yes,noop,noop,run,extension,noop};
const clap_plugin_factory_t factory{
    [](const clap_plugin_factory_t*){return 1u;},
    [](const clap_plugin_factory_t*,uint32_t){return &desc;},
    [](const clap_plugin_factory_t*,const clap_host_t *host,const char*){data.host=host;return &plugin;}
};
}
extern "C" __declspec(dllexport) const clap_plugin_entry_t clap_entry{
    CLAP_VERSION,[](const char*){return true;},[](){},[](const char*)->const void*{return &factory;}
};
