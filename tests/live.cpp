#include "../source/client.hpp"
#include "../source/video.hpp"
int main() {
    Video video;
    std::vector<uint32_t> screen(1280*720);
    if (video.decode({1,2,3})) return 1;
    int frames = 0;
    auto result = view("127.0.0.1", 18090, [&]{ return frames < 5; }, [&](const auto& jpeg) {
        if (jpeg.size() < 4 || jpeg[0]!=255 || jpeg[1]!=216 || jpeg.back()!=217) return false;
        if (!video.decode(jpeg)) return false;
        video.render(screen.data(), 1280);
        if (screen.front() == screen.back() || (screen.front() >> 24) != 255) return false;
        ++frames;
        return true;
    });
    printf("%s after %d frames\n", result, frames);
    return frames < 5;
}
