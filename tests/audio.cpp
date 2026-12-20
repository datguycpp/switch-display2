#include "../source/audio.hpp"
#include <cassert>
#include <chrono>
#include <cmath>

int main(int argc, char** argv) {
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
