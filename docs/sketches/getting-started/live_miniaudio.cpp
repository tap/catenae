// Step 3, through the sound card with miniaudio.

#include <miniaudio.h>

#include <cstdio>

#include "bassline.h"

static void callback(ma_device* device, void* out, const void*, ma_uint32 frames) {
    static_cast<bassline*>(device->pUserData)->render(static_cast<float*>(out), frames);
}

int main() {
    bassline song;

    ma_device_config config  = ma_device_config_init(ma_device_type_playback);
    config.playback.format   = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate        = 48000;
    config.dataCallback      = callback;
    config.pUserData         = &song;

    ma_device device;
    if (ma_device_init(nullptr, &config, &device) != MA_SUCCESS || ma_device_start(&device) != MA_SUCCESS) {
        std::puts("No sound card would open.");
        return 1;
    }
    std::puts("Playing. Press Enter to stop.");
    std::getchar();
    ma_device_uninit(&device);
    return 0;
}
