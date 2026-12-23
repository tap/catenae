/// @file live.cpp
/// @brief Getting started, step 3: the bassline through the sound card, by RtAudio, until Enter.
//
// Copyright 2026 Timothy Place

// ANCHOR: all
#include <cstdio>

#include <RtAudio.h>

#include "bassline.h"
#include "flush_to_zero.h"

// RtAudio calls this whenever the sound card wants more: `frames` stereo frames into `out`.
int callback(void* out, void*, unsigned int frames, double, RtAudioStreamStatus, void*) {
    flush_subnormals_on_this_thread(); // this thread is RtAudio's, not main's: a register write each time
    render(static_cast<float*>(out), frames);
    return 0;
}


int main() {
    synth.reset(memory.state);

    RtAudio                   audio;
    RtAudio::StreamParameters output;
    output.deviceId     = audio.getDefaultOutputDevice();
    output.nChannels    = 2;
    unsigned int frames = 256;

    if (audio.openStream(&output, nullptr, RTAUDIO_FLOAT32, 48000, &frames, callback) != RTAUDIO_NO_ERROR
        || audio.startStream() != RTAUDIO_NO_ERROR) {
        std::puts("No sound card would open.");
        return 1;
    }
    std::puts("Playing. Press Enter to stop.");
    std::getchar();
    audio.closeStream();
    return 0;
}


// ANCHOR_END: all
