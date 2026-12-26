#pragma once
#include <memory>
namespace audio {
class Studio;
class SystemControls {
public:
    explicit SystemControls(Studio &studio,void *hwnd);
    ~SystemControls();
    static bool handle(Studio &studio,void *message);
private:
    struct State;
    std::unique_ptr<State> d;
};
}
