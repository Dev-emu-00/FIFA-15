#include <cstdint>

namespace fifa15 {

struct AudioRuntimeState {
    bool initialized = false;
};

static AudioRuntimeState audioState;

bool initializeAudioRuntime() {
    audioState.initialized = false;
    return false;
}

void shutdownAudioRuntime() {
    audioState.initialized = false;
}

bool isAudioRuntimeInitialized() {
    return audioState.initialized;
}

}
