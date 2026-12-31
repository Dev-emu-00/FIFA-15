#include <cstdint>

namespace fifa15 {

struct XboxKernelState {
    bool initialized = false;
};

static XboxKernelState kernelState;

bool initializeXboxKernel() {
    kernelState.initialized = true;
    return true;
}

void shutdownXboxKernel() {
    kernelState.initialized = false;
}

bool isXboxKernelInitialized() {
    return kernelState.initialized;
}

}
