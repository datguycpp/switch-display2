#include "../source/mouse.hpp"
#include <cassert>
#include <cstdlib>
int main(int argc, char** argv) {
    assert(argc == 2);
    Mouse mouse;
    assert(mouse.open("127.0.0.1", "12345678", std::atoi(argv[1])));
    MouseInput input;
    input.touches = 1;
    input.x = 640;
    input.y = 360;
    assert(mouse.update(input, 0));
    input.x += 20;
    assert(mouse.update(input, 20));
    input.touches = 2;
    assert(mouse.update(input, 40));
    input.touches = 1;
    assert(mouse.update(input, 60));
    input = {};
    input.stickX = 4000;
    input.right = true;
    assert(mouse.update(input, 80));
    input.stickX = -32768;
    input.stickY = 32767;
    input.wheelY = -32768;
    assert(mouse.update(input, 150));
    input = {};
    input.left = true;
    assert(mouse.update(input, 170));
    assert(mouse.update(input, 500));
}
