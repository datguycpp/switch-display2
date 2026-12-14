#include "../source/h264.hpp"
#include <cassert>
#include <cstring>

int main() {
    H264Stream headers;
    std::string response = "HTTP/1.0 200 OK\r\nContent-Type: video/h264\r\n\r\nabc";
    std::string body;
    auto sink = [&](const uint8_t* data, int n) -> const char* {
        body.append((const char*)data, n);
        return nullptr;
    };
    for (uint8_t c : response) assert(!headers.feed(&c, 1, sink));
    assert(body == "abc");
    response.replace(9, 3, "503");
    assert(H264Stream().feed((const uint8_t*)response.data(), response.size(), sink));
    response.assign(8193, 'x');
    assert(H264Stream().feed((const uint8_t*)response.data(), response.size(), sink));
    for (int attempt = 0; attempt < 2; ++attempt) {
        int frames = 0;
        bool motion = false;
        std::vector<uint8_t> first;
        auto status = viewH264("127.0.0.1", 18091, [&]{ return frames < 35; },
            [&](const uint8_t* rgba) {
                assert(rgba[3] == 255);
                if (!frames++) first.assign(rgba, rgba+1280*720*4);
                else if (memcmp(first.data(), rgba, first.size())) motion = true;
            });
        printf("%s after %d frames\n", status, frames);
        if (frames < 35 || !motion) return 1;
    }
}
