// Step 3, through the sound card with RtAudio.

#include <RtAudio.h>

#include <cstdio>

#include "bassline.h"

static int callback(void* out, void*, unsigned int frames, double, RtAudioStreamStatus, void* user) {
    static_cast<bassline*>(user)->render(static_cast<float*>(out), frames);
    return 0;
}

int main() {
    bassline song;

    RtAudio                   audio;
    RtAudio::StreamParameters output;
    output.deviceId   = audio.getDefaultOutputDevice();
    output.nChannels  = 2;
    unsigned int frames = 256;

    if (audio.openStream(&output, nullptr, RTAUDIO_FLOAT32, 48000, &frames, callback, &song) != RTAUDIO_NO_ERROR
        || audio.startStream() != RTAUDIO_NO_ERROR) {
        std::puts("No sound card would open.");
        return 1;
    }
    std::puts("Playing. Press Enter to stop.");
    std::getchar();
    audio.closeStream();
    return 0;
}
