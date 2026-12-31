#include <cstdint>
#include <cstddef>
#include <vector>

namespace fifa15 {

struct XexImage {
    std::vector<uint8_t> data;
    uint32_t entryPoint = 0;
    uint32_t imageBase = 0;
    bool loaded = false;
};

static XexImage xexImage;

bool loadXexImage(const uint8_t* buffer, size_t size) {
    xexImage = XexImage{};

    if (buffer == nullptr || size < 4) {
        return false;
    }

    xexImage.data.assign(buffer, buffer + size);
    xexImage.loaded = true;

    return true;
}

void unloadXexImage() {
    xexImage = XexImage{};
}

bool isXexLoaded() {
    return xexImage.loaded;
}

uint32_t getXexEntryPoint() {
    return xexImage.entryPoint;
}

uint32_t getXexImageBase() {
    return xexImage.imageBase;
}

}
