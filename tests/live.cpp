#include "../source/client.hpp"
int main() {
    int frames = 0;
    auto result = view("127.0.0.1", 18090, [&]{ return frames < 5; }, [&](const auto& jpeg) {
        if (jpeg.size() < 4 || jpeg[0]!=255 || jpeg[1]!=216 || jpeg.back()!=217) return false;
        ++frames;
        return true;
    });
    printf("%s after %d frames\n", result, frames);
    return frames < 5;
}
