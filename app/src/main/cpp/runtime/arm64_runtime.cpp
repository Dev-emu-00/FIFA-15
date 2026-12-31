#include <cstdint>
#include <cstddef>
#include <cstring>

namespace fifa15 {

struct RuntimeState {
    uint64_t registers[32]{};
    uint32_t pc = 0;
    bool initialized = false;
};

static RuntimeState runtime;

bool initializeRuntime(uint32_t entryPoint) {
    std::memset(&runtime, 0, sizeof(runtime));
    runtime.pc = entryPoint;
    runtime.initialized = true;
    return true;
}

void shutdownRuntime() {
    runtime.initialized = false;
}

bool isRuntimeInitialized() {
    return runtime.initialized;
}

}
