#pragma once
#include "Channel.h"
#include <windows.h>
#include <clap/entry.h>
#include <clap/factory/plugin-factory.h>
#include <clap/ext/audio-ports.h>
#include <clap/ext/audio-ports-config.h>
#include <clap/ext/latency.h>
#include <clap/ext/params.h>
#include <clap/ext/state.h>
#include <clap/ext/render.h>
#include <atomic>
#include <algorithm>
#include <vector>
#include <array>
#include <cmath>
#include <cstring>

namespace bridge {
class ClapEffect {
    HMODULE dll=nullptr;
    const clap_plugin_entry_t *entry=nullptr;
    const clap_plugin_t *plugin=nullptr;
    const clap_plugin_state_t *state=nullptr;
    const clap_plugin_params_t *controls=nullptr;
    bool ready=false,active=false,playing=false;
    std::atomic_bool callback=false,restart=false,latencyChanged=false;
    clap_host_t host{CLAP_VERSION,this,"Auralis","Auralis","","1.2",
        [](const clap_host_t*,const char *id)->const void*{
            static const clap_host_latency_t latency{[](const clap_host_t *h){
                static_cast<ClapEffect*>(h->host_data)->latencyChanged=true;
            }};
            return id && !std::strcmp(id,CLAP_EXT_LATENCY)?&latency:nullptr;
        },
        [](const clap_host_t *h){static_cast<ClapEffect*>(h->host_data)->restart=true;},
        [](const clap_host_t*){},
        [](const clap_host_t *h){static_cast<ClapEffect*>(h->host_data)->callback=true;}};
    struct Param {double lo,hi,old;uint32_t flags;void *cookie;};
    std::array<Param,maxControls> params{};
    std::array<clap_event_param_value_t,maxControls> events{};
    uint32_t count=0,used=0;
    int64_t clock=0;
    template<class T> const T *ext(const char *id) {return static_cast<const T*>(plugin->get_extension(plugin,id));}
    bool setIO(Channel &m) {
        auto *ports=ext<clap_plugin_audio_ports_t>(CLAP_EXT_AUDIO_PORTS);
        if(!ports)return false;
        auto check=[&](uint32_t n) {
            for(bool input:{true,false}) {
                clap_audio_port_info_t info{};
                if(ports->count(plugin,input)!=1 || !ports->get(plugin,0,input,&info) || info.channel_count!=n)return false;
            }
            return true;
        };
        auto *configs=ext<clap_plugin_audio_ports_config_t>(CLAP_EXT_AUDIO_PORTS_CONFIG);
        for(uint32_t n:{uint32_t(m.channels),2u,6u,8u,4u}) {
            if(n>uint32_t(m.channels) && m.offline!=2)continue;
            if(check(n)){m.channels=n;return true;}
            if(!configs)continue;
            const auto total=std::min(1024u,configs->count(plugin));
            for(uint32_t j=0;j<total;j++) {
                clap_audio_ports_config_t info{};
                if(!configs->get(plugin,j,&info) || info.main_input_channel_count!=n || info.main_output_channel_count!=n)continue;
                if(configs->select(plugin,info.id) && check(n)){m.channels=n;return true;}
            }
        }
        return false;
    }
    void parameters(Channel &m) {
        if(!controls)return;
        const auto total=std::min(65536u,controls->count(plugin));
        for(uint32_t i=0;i<total && count<maxControls;++i) {
            clap_param_info_t info{};
            if(!controls->get_info(plugin,i,&info) || !std::isfinite(info.min_value) || !std::isfinite(info.max_value) ||
               info.max_value<=info.min_value || info.flags&(CLAP_PARAM_IS_HIDDEN|CLAP_PARAM_IS_READONLY|CLAP_PARAM_IS_BYPASS))continue;
            auto &p=m.params[count];
            auto &v=params[count];
            double val=info.default_value;
            controls->get_value(plugin,info.id,&val);
            double x=std::clamp((val-info.min_value)/(info.max_value-info.min_value),0.,1.);
            if(!std::isfinite(x))x=0;
            v={info.min_value,info.max_value,x,info.flags,info.cookie};
            p.id=info.id;
            p.steps=info.flags&CLAP_PARAM_IS_STEPPED?int(std::min(1000000.,v.hi-v.lo)):0;
            info.name[sizeof(info.name)-1]=0;
            MultiByteToWideChar(CP_UTF8,0,info.name,int(strnlen(info.name,127)),reinterpret_cast<wchar_t*>(p.title),127);
            p.title[127]=0;p.initial=m.values[count]=x;
            ++count;
        }
        m.count=count;
    }
public:
    int load(Channel &m) {
        if(m.channels<2 || m.channels>maxChannels || m.path[pathSize-1] || m.rate<8000 || m.rate>768000)return 1;
        dll=LoadLibraryExW(m.path,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if(!dll)return 1;
        entry=reinterpret_cast<const clap_plugin_entry_t*>(GetProcAddress(dll,"clap_entry"));
        if(!entry || !clap_version_is_compatible(entry->clap_version))return 2;
        std::string path(WideCharToMultiByte(CP_UTF8,0,m.path,-1,nullptr,0,nullptr,nullptr),0);
        WideCharToMultiByte(CP_UTF8,0,m.path,-1,path.data(),int(path.size()),nullptr,nullptr);
        if(!entry->init(path.c_str()))return 2;
        ready=true;
        auto factory=static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
        if(!factory)return 2;
        uint32_t total=std::min(4096u,factory->get_plugin_count(factory));
        for(uint32_t i=0;i<total;++i) {
            auto *desc=factory->get_plugin_descriptor(factory,i);
            if(!desc || !desc->id || !clap_version_is_compatible(desc->clap_version))continue;
            auto *p=factory->create_plugin(factory,&host,desc->id);
            if(!p)continue;
            if(!p->init(p)){p->destroy(p);continue;}
            plugin=p;
            if(!setIO(m)){p->destroy(p);plugin=nullptr;continue;}
            if(desc->name)strncpy_s(m.name,desc->name,_TRUNCATE);
            if(desc->vendor)strncpy_s(m.vendor,desc->vendor,_TRUNCATE);
            break;
        }
        if(!plugin)return 5;
        controls=ext<clap_plugin_params_t>(CLAP_EXT_PARAMS);
        state=ext<clap_plugin_state_t>(CLAP_EXT_STATE);
        if(m.length>0) {
            if(!state || m.length>maxState)return 8;
            struct Source {Channel *m;uint32_t offset;};
            Source data{&m,0};
            clap_istream_t in{&data,[](const clap_istream_t *s,void *buffer,uint64_t size)->int64_t {
                auto &v=*static_cast<Source*>(s->ctx);
                size=std::min<uint64_t>(size,v.m->length-v.offset);
                std::memcpy(buffer,v.m->state+v.offset,size);v.offset+=uint32_t(size);return int64_t(size);
            }};
            if(!state->load(plugin,&in) || !setIO(m))return 8;
        }
        parameters(m);
        if(auto r=ext<clap_plugin_render_t>(CLAP_EXT_RENDER))
            r->set(plugin,m.offline==1?CLAP_RENDER_OFFLINE:CLAP_RENDER_REALTIME);
        if(!plugin->activate(plugin,double(m.rate),1,blockSize))return 6;
        active=true;
        if(auto latency=ext<clap_plugin_latency_t>(CLAP_EXT_LATENCY))m.latency=latency->get(plugin);
        playing=plugin->start_processing(plugin);
        return playing?0:6;
    }
    void idle() {
        if(callback.exchange(false) && plugin && plugin->on_main_thread)plugin->on_main_thread(plugin);
    }
    bool save(Channel &m) {
        m.length=0;
        if(!state)return false;
        clap_ostream_t out{&m,[](const clap_ostream_t *s,const void *buffer,uint64_t size)->int64_t {
            auto &m=*static_cast<Channel*>(s->ctx);
            if(size>maxState-m.length)return -1;
            std::memcpy(m.state+m.length,buffer,size);m.length+=uint32_t(size);
            return int64_t(size);
        }};
        return state->save(plugin,&out);
    }
    bool run(Channel &m,int n) {
        if(n<=0 || n>blockSize || m.channels<2 || m.channels>maxChannels)return false;
        if(restart.exchange(false)) {
            if(playing) {plugin->stop_processing(plugin);playing=false;}
            if(active) {plugin->deactivate(plugin);active=false;}
            const auto channels=m.channels;
            if(!setIO(m) || channels!=m.channels || !plugin->activate(plugin,double(m.rate),1,blockSize))return false;
            active=true;
            playing=plugin->start_processing(plugin);
            if(!playing)return false;
            latencyChanged=true;
        }
        used=0;
        for(uint32_t i=0;i<count;++i) {
            auto &v=params[i];double x=m.values[i];
            if(x==v.old || !std::isfinite(x) || x<0 || x>1)continue;
            auto &e=events[used++];v.old=x;
            e.header={sizeof(e),0,CLAP_CORE_EVENT_SPACE_ID,CLAP_EVENT_PARAM_VALUE,0};
            e.param_id=m.params[i].id;e.cookie=v.cookie;
            e.note_id=-1;e.port_index=e.channel=e.key=-1;
            const double val=v.lo+x*(v.hi-v.lo);
            e.value=(v.flags&CLAP_PARAM_IS_STEPPED)?std::round(val):val;
        }
        clap_input_events_t inputEvents{this,
            [](const clap_input_events_t *s){return static_cast<ClapEffect*>(s->ctx)->used;},
            [](const clap_input_events_t *s,uint32_t i)->const clap_event_header_t*{
                auto &e=*static_cast<ClapEffect*>(s->ctx);return i<e.used?&e.events[i].header:nullptr;
            }};
        clap_output_events_t outputEvents{nullptr,[](const clap_output_events_t*,const clap_event_header_t*){return false;}};
        float *ins[maxChannels]{},*outs[maxChannels]{};
        for(int i=0;i<m.channels;i++){ins[i]=m.input[i];outs[i]=m.output[i];std::fill_n(outs[i],n,0.f);}
        clap_audio_buffer_t in{ins,nullptr,uint32_t(m.channels),0,0},out{outs,nullptr,uint32_t(m.channels),0,0};
        clap_process_t p{};p.steady_time=clock;p.frames_count=n;p.audio_inputs=&in;p.audio_outputs=&out;
        p.audio_inputs_count=p.audio_outputs_count=1;p.in_events=&inputEvents;p.out_events=&outputEvents;
        clock+=n;
        const auto ok=plugin->process(plugin,&p)!=CLAP_PROCESS_ERROR;
        if(latencyChanged.exchange(false) || used || !m.projectFrame)
            if(auto latency=ext<clap_plugin_latency_t>(CLAP_EXT_LATENCY))m.latency=latency->get(plugin);
        return ok;
    }
    ~ClapEffect(){
        if(playing)plugin->stop_processing(plugin);
        if(active)plugin->deactivate(plugin);
        if(plugin)plugin->destroy(plugin);
        if(ready)entry->deinit();
        if(dll)FreeLibrary(dll);
    }
};
}
