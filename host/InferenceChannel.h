#pragma once
#include <cstdint>

namespace gpuwire {
constexpr uint32_t version=1;
constexpr int countLimit=8,rankLimit=8;
constexpr uint32_t maxBytes=256*1024*1024;
struct Tensor {
    char name[160]{};
    int64_t shape[rankLimit]{};
    int32_t rank=0,type=0;
    uint32_t bytes=0;
};
struct Call {
    uint32_t protocol=version;
    int32_t inputs=0,outputs=0;
    Tensor in[countLimit]{},out[countLimit]{};
};
struct Result {
    uint32_t protocol=version;
    int32_t outputs=0,peakMiB=0;
    char message[1024]{};
    Tensor out[countLimit]{};
};
}
