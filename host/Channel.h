#pragma once
#include <cstdint>

// One block per independent plugin process. Only fixed-size values and sample
// planes cross the event boundary. No plugin-owned addresses are shared.
namespace bridge {
inline constexpr int blockSize=4096, maxControls=512, pathSize=4096, maxChannels=8, maxState=2*1024*1024;
struct Control {
    uint32_t id;
    int32_t steps;
    char16_t title[128];
    double initial;
};
struct alignas(64) Channel {
    wchar_t path[pathSize];
    uint32_t parent;
    int32_t rate,offline,status,count,frames,channels;
    uint32_t latency,length;
    int64_t projectFrame;
    char name[128],vendor[128];
    Control params[maxControls];
    alignas(64) double values[maxControls];
    alignas(64) float input[maxChannels][blockSize];
    alignas(64) float output[maxChannels][blockSize];
    alignas(64) unsigned char state[maxState];
};
}
