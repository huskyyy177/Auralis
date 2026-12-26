#include "SystemControls.h"
#include <windows.h>
#include <roapi.h>
#include <SystemMediaTransportControlsInterop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include "Studio.h"

namespace audio {
namespace {
using namespace winrt::Windows::Media;
using Button=SystemMediaTransportControlsButton;
constexpr unsigned mediaKeyMessage=WM_APP+0x239,positionMessage=mediaKeyMessage+1;
}
struct SystemControls::State:QObject {
    Studio &desk;
    SystemMediaTransportControls controls{nullptr};
    winrt::event_token buttons{},seek{};
    bool initialized=false,enabled=false;
    QElapsedTimer clock;
    QString currentTitle,currentArtist,currentAlbum;
    State(Studio &s,HWND hwnd):desk(s) {
        HRESULT init=RoInitialize(RO_INIT_SINGLETHREADED);
        initialized=SUCCEEDED(init);
        if(!initialized && init!=RPC_E_CHANGED_MODE)return;
        try {
            auto interop=winrt::get_activation_factory<SystemMediaTransportControls,ISystemMediaTransportControlsInterop>();
            winrt::check_hresult(interop->GetForWindow(hwnd,winrt::guid_of<SystemMediaTransportControls>(),winrt::put_abi(controls)));
            controls.IsEnabled(false);
            buttons=controls.ButtonPressed([hwnd](auto const&,auto const &args){
                PostMessageW(hwnd,mediaKeyMessage,WPARAM(args.Button()),0);
            });
            seek=controls.PlaybackPositionChangeRequested([hwnd](auto const&,auto const &args){
                PostMessageW(hwnd,positionMessage,0,LPARAM(args.RequestedPlaybackPosition().count()));
            });
            controls.IsPlayEnabled(true);controls.IsStopEnabled(true);controls.IsPauseEnabled(true);
            connect(&s,&Studio::statusChanged,this,[this]{refresh();});
            connect(&s,&Studio::currentChanged,this,[this]{refresh();});
            connect(&s,&Studio::queueChanged,this,[this]{refresh();});
            connect(&s,&Studio::prefsChanged,this,[this]{
                bool on=flag(desk.prefs(),"mediaKeys",true);
                if((enabled && !on) || (!enabled && on && desk.status()))refresh();
            });
            connect(&s,&Studio::positionChanged,this,[this]{
                if(enabled && (!clock.isValid() || clock.elapsed()>900))timeline();
            });
            refresh();
        } catch(const winrt::hresult_error &e) {
            qWarning()<<"System media controls unavailable"<<Qt::hex<<e.code().value;
        }
    }
    void refresh() {
        if(!controls)return;
        try {
            auto source=desk.current();
            bool on=flag(desk.prefs(),"mediaKeys",true) && desk.status() && !source.isEmpty() && str(source,"type")!="capture";
            if(!on && !enabled)return;
            if(on!=enabled) {controls.IsEnabled(on);enabled=on;}
            if(!on) {
                controls.PlaybackStatus(MediaPlaybackStatus::Stopped);
                auto u=controls.DisplayUpdater();u.ClearAll();u.Update();
                currentTitle.clear();currentArtist.clear();currentAlbum.clear();
                return;
            }
            auto title=displayName(source,desk.english()),artist=str(source,"artist"),album=str(source,"album");
            if(title!=currentTitle || artist!=currentArtist || album!=currentAlbum) {
                auto info=controls.DisplayUpdater();
                info.Type(MediaPlaybackType::Music);
                auto props=info.MusicProperties();
                props.Title(winrt::hstring(title.toStdWString()));
                props.Artist(winrt::hstring(artist.toStdWString()));
                props.AlbumTitle(winrt::hstring(album.toStdWString()));
                info.Update();
                currentTitle=title;currentArtist=artist;currentAlbum=album;
            }
            bool canSkip=desk.queue().size()>1 && !desk.blind();
            controls.IsPreviousEnabled(canSkip);controls.IsNextEnabled(canSkip);
            controls.PlaybackStatus(desk.status()==1?MediaPlaybackStatus::Playing:MediaPlaybackStatus::Paused);
            timeline();
        } catch(const winrt::hresult_error &e) {qWarning()<<"System controls update"<<Qt::hex<<e.code().value;}
    }
    void timeline() {
        clock.restart();
        if(!enabled)return;
        try {
            using Time=winrt::Windows::Foundation::TimeSpan;
            auto end=Time(qRound64(std::max(0.,desk.duration())*1.e7));
            SystemMediaTransportControlsTimelineProperties timeline;
            timeline.StartTime(Time::zero());timeline.EndTime(end);
            timeline.MinSeekTime(Time::zero());timeline.MaxSeekTime(end);
            timeline.Position(std::clamp(Time(qRound64(desk.position()*1.e7)),Time::zero(),end));
            controls.UpdateTimelineProperties(timeline);
        } catch(const winrt::hresult_error &) {}
    }
    ~State() override {
        if(controls) {
            controls.ButtonPressed(buttons);
            controls.PlaybackPositionChangeRequested(seek);
            try {controls.IsEnabled(false);} catch(...) {}
            controls=nullptr;
        }
        if(initialized)RoUninitialize();
    }
};
SystemControls::SystemControls(Studio &s,void *hwnd):d(std::make_unique<State>(s,static_cast<HWND>(hwnd))) {}
SystemControls::~SystemControls()=default;
bool SystemControls::handle(Studio &desk,void *message) {
    auto *m=static_cast<MSG*>(message);
    if(m->message!=mediaKeyMessage && m->message!=positionMessage)return false;
    if(!flag(desk.prefs(),"mediaKeys",true))return false;
    if(m->message==positionMessage)desk.seek(double(m->lParam)/1.e7);
    else switch(Button(m->wParam)) {
        case Button::Play:desk.play();break;
        case Button::Pause:desk.pause();break;
        case Button::Stop:desk.stop();break;
        case Button::Next:if(!desk.blind())desk.next(1);break;
        case Button::Previous:if(!desk.blind())desk.next(-1);break;
        default:return false;
    }
    return true;
}
}
