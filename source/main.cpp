#include <switch.h>
#include "h264.hpp"
#include "video.hpp"

static bool edit(char* ip, size_t size) {
    SwkbdConfig keyboard{};
    if (R_FAILED(swkbdCreate(&keyboard, 0))) return false;
    swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetHeaderText(&keyboard, "Computer IPv4 address");
    swkbdConfigSetInitialText(&keyboard, ip);
    swkbdConfigSetStringLenMax(&keyboard, 15);
    char text[16]{};
    Result rc = swkbdShow(&keyboard, text, sizeof(text));
    swkbdClose(&keyboard);
    in_addr addr{};
    if (R_FAILED(rc) || inet_pton(AF_INET, text, &addr) != 1) return false;
    snprintf(ip, size, "%s", text);
    return true;
}

static const char* display(const char* ip, PadState& pad, bool& quit, bool h264) {
    Framebuffer fb{};
    if (R_FAILED(framebufferCreate(&fb, nwindowGetDefault(), 1280, 720,
                                   PIXEL_FORMAT_RGBA_8888, 2))) return "Display setup failed";
    if (R_FAILED(framebufferMakeLinear(&fb))) {
        framebufferClose(&fb);
        return "Framebuffer allocation failed";
    }
    Video video;
    auto running = [&]() {
        if (!appletMainLoop()) quit = true;
        padUpdate(&pad);
        auto down = padGetButtonsDown(&pad);
        if (down & HidNpadButton_Plus) quit = true;
        return !quit && !(down & HidNpadButton_B);
    };
    auto draw = [&](const auto& jpeg) {
        if (!video.decode(jpeg)) return false;
        u32 stride;
        auto dst = static_cast<u32*>(framebufferBegin(&fb, &stride));
        video.render(dst, stride / sizeof(u32));
        framebufferEnd(&fb);
        return true;
    };
    auto present = [&](const uint8_t* pixels) {
        u32 stride;
        auto dst = static_cast<uint8_t*>(framebufferBegin(&fb, &stride));
        for (int row = 0; row < 720; ++row)
            memcpy(dst + row * stride, pixels + row * 5120, 5120);
        framebufferEnd(&fb);
    };
    auto status = h264 ? viewH264(ip, 8090, running, present) : view(ip, 8090, running, draw);
    framebufferClose(&fb);
    return status;
}

int main() {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    bool network = R_SUCCEEDED(socketInitializeDefault());
    char ip[16]{};
    bool quit = false;
    bool h264 = true;
    const char* status = network ? "Enter your computer's LAN address." : "Socket setup failed.";
    while (!quit) {
        consoleInit(nullptr);
        bool connectNow = false;
        while (true) {
            if (!appletMainLoop()) { quit = true; break; }
            padUpdate(&pad);
            auto down = padGetButtonsDown(&pad);
            if (down & HidNpadButton_Plus) { quit = true; break; }
            if (down & HidNpadButton_Y) h264 = !h264;
            if (network && (down & HidNpadButton_X)) {
                status = edit(ip, sizeof(ip)) ? "Ready" : "Cancelled or invalid IPv4 address";
                padUpdate(&pad);
            } else if (network && ip[0] && (down & HidNpadButton_A)) {
                connectNow = true;
                break;
            }
            printf("\x1b[2J\x1b[4;6H\x1b[36mSWITCH DISPLAY   /   0.2.0\x1b[0m"
                   "\x1b[8;6HComputer    %s : 8090"
                   "\x1b[11;6H%s"
                   "\x1b[14;6H[Y] Mode    %s"
                   "\x1b[16;6H[X] Edit IP       [A] Connect       [+] Exit"
                   "\x1b[18;6HPress B while viewing to disconnect.",
                   ip[0] ? ip : "unset", status, h264 ? "H.264 / NVDEC" : "MJPEG");
            consoleUpdate(nullptr);
        }
        consoleExit(nullptr);
        if (connectNow) status = display(ip, pad, quit, h264);
    }
    if (network) socketExit();
    return 0;
}
