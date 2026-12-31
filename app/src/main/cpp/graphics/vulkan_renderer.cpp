#include <cstdint>

namespace fifa15 {

struct VulkanRendererState {
    bool initialized = false;
};

static VulkanRendererState rendererState;

bool initializeVulkanRenderer() {
    rendererState.initialized = false;
    return false;
}

void shutdownVulkanRenderer() {
    rendererState.initialized = false;
}

bool isVulkanRendererInitialized() {
    return rendererState.initialized;
}

}
