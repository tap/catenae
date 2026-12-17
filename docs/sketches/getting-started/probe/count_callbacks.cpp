// Not a step: counts what miniaudio's null device asks the callback for in one second.
#include <miniaudio.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include "../bassline.h"
static std::atomic<unsigned> calls{0}, total{0}, smallest{1u << 30}, largest{0};
static bassline song;
static void callback(ma_device*, void* out, const void*, ma_uint32 frames) {
    song.render(static_cast<float*>(out), frames);
    ++calls; total += frames;
    if (frames < smallest) smallest = frames;
    if (frames > largest) largest = frames;
}
int main() {
    ma_backend backend = ma_backend_null;
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32; config.playback.channels = 2; config.sampleRate = 48000;
    config.dataCallback = callback;
    ma_device device;
    if (ma_device_init_ex(&backend, 1, nullptr, &config, &device) != MA_SUCCESS || ma_device_start(&device) != MA_SUCCESS) return 1;
    std::this_thread::sleep_for(std::chrono::seconds(1));
    ma_device_uninit(&device);
    std::printf("%u callbacks, %u frames, each %u to %u frames\n", calls.load(), total.load(), smallest.load(), largest.load());
}
