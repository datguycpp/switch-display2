#include "../source/audio.hpp"
#include <cassert>
#include <chrono>
#include <cmath>

static void checkPackets() {
    AudioReceiver audio;
    assert(audio.open("127.0.0.1", 0));
    int count = 0;
    auto play = [&](const auto&) { ++count; };
    // Opus 20 ms silence, with a sequence number just before wrap.
    uint8_t data[17] = {'S','D','O','1',0,0,0,0,0,0,0,0,255,255,0xf8,0xff,0xfe};
    audio.packet(data, 14, play);
    data[4] = 1;
    audio.packet(data, 17, play);
    assert(!count);
    data[4] = 0;
    audio.packet(data, 17, play);
    audio.packet(data, 17, play);
    assert(count == 1);
    data[12] = data[13] = 0;
    audio.packet(data, 17, play);
    assert(count == 2);
    data[13] = 2;
    audio.packet(data, 17, play);
    assert(count == 4); // one concealed packet
    data[13] = 1;
    audio.packet(data, 17, play);
    assert(count == 4);
}

int main(int argc, char** argv) {
    checkPackets();
    assert(argc == 2);
    AudioReceiver audio;
    assert(audio.open("127.0.0.1", 0x0123456789abcdefULL));
    int frames = 0, crossings[2]{}, last[2]{};
    size_t video = 0;
    auto play = [&](const AudioReceiver::Samples& pcm) {
        for (size_t i=0; i<pcm.size(); ++i) {
            int c = i%2;
            if (pcm[i] > 150 && last[c] < 0) ++crossings[c];
            if (std::abs(pcm[i]) > 150) last[c] = pcm[i];
        }
        ++frames;
    };
    using namespace std::chrono;
    auto deadline = steady_clock::now()+seconds(7);
    auto running = [&] {
        audio.pump(play);
        return frames < 30 && steady_clock::now() < deadline;
    };
    auto status = receiveStream("127.0.0.1", 8090, argv[1], running,
        [&](const uint8_t*, int n) -> const char* { video += n; return nullptr; }, audio.header());
    printf("%s %s: %zu bytes of video response, %d audio packets\n", argv[1], status, video, frames);
    assert(video > 1024 && frames >= 30);
    for (int c=0; c<2; ++c) {
        double hz = crossings[c]/(frames*0.02);
        printf("channel %d: %.1f Hz\n", c, hz);
        assert(std::abs(hz-(c ? 660 : 440)) < 15);
    }
}
