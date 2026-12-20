#pragma once
#include <switch.h>
#include "audio.hpp"

// libnx owns each page from submission until the corresponding release.
// Keep the pages off the main thread's stack.
class Playback {
    static constexpr int capacity = 4;
    alignas(4096) inline static uint8_t pages[capacity][4096];
    AudioOutBuffer buffers[capacity]{};
    bool busy[capacity]{};
    bool initialized = false, playing = false;
    AudioReceiver receiver;

    void submit(const AudioReceiver::Samples& pcm) {
        for (int i=0; i<capacity; ++i) {
            AudioOutBuffer* released = nullptr;
            u32 count = 0;
            if (R_FAILED(audoutGetReleasedAudioOutBuffer(&released, &count))) {
                failed = true;
                return;
            }
            if (!count) break;
            for (int j=0; j<capacity; ++j)
                if (released == &buffers[j]) busy[j] = false;
        }
        if (muted) return;
        for (int i=0; i<capacity; ++i) {
            if (busy[i]) continue;
            memcpy(pages[i], pcm.data(), sizeof(pcm));
            auto& buffer = buffers[i];
            buffer = {};
            buffer.buffer = pages[i];
            buffer.buffer_size = sizeof(pages[i]);
            buffer.data_size = sizeof(pcm);
            if (R_FAILED(audoutAppendAudioOutBuffer(&buffer))) failed = true;
            else busy[i] = true;
            return;
        }
        // Drop an excess frame instead of extending the playback delay.
    }

public:
    bool muted = false, failed = false;
    ~Playback() {
        if (playing) audoutStopAudioOut();
        if (initialized) audoutExit();
    }
    bool open(const char* ip) {
        if (!receiver.open(ip, randomGet64())) return false;
        initialized = R_SUCCEEDED(audoutInitialize());
        if (!initialized || audoutGetSampleRate() != 48000 || audoutGetChannelCount() != 2)
            return false;
        playing = R_SUCCEEDED(audoutStartAudioOut());
        return playing;
    }
    const char* header() const { return receiver.header(); }
    bool received() const { return receiver.received(); }
    void pump() {
        if (playing && !failed)
            receiver.pump([this](const auto& pcm) { submit(pcm); });
    }
};
