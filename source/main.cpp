#include <switch.h>
#include "h264.hpp"
#include "video.hpp"
#include "mouse.hpp"
#include "playback.hpp"
#include "discovery.hpp"
#include <chrono>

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

static bool enterPin(char* pin) {
    SwkbdConfig keyboard{};
    if (R_FAILED(swkbdCreate(&keyboard, 0))) return false;
    swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetType(&keyboard, SwkbdType_NumPad);
    swkbdConfigSetHeaderText(&keyboard, "8-digit mouse PIN from Mac terminal");
    swkbdConfigSetStringLenMin(&keyboard, 8);
    swkbdConfigSetStringLenMax(&keyboard, 8);
    char text[16]{};
    Result rc = swkbdShow(&keyboard, text, sizeof(text));
    swkbdClose(&keyboard);
    if (R_FAILED(rc) || strlen(text) != 8 || strspn(text, "0123456789") != 8) return false;
    memcpy(pin, text, 9);
    return true;
}

static MouseInput sample(PadState& pad) {
    MouseInput in;
    auto stick = padGetStickPos(&pad, 0);
    in.stickX = stick.x;
    in.stickY = stick.y;
    in.wheelY = padGetStickPos(&pad, 1).y;
    auto buttons = padGetButtons(&pad);
    in.left = buttons & HidNpadButton_ZR;
    in.right = buttons & HidNpadButton_ZL;
    HidTouchScreenState state{};
    if (hidGetTouchScreenStates(&state, 1) && state.count) {
        in.touches = state.count;
        in.x = state.touches[0].x;
        in.y = state.touches[0].y;
    }
    return in;
}

static const char* display(const char* ip, PadState& pad, bool& quit, bool h264, const char* pin, bool audio) {
    Playback output;
    if (audio && !output.open(ip)) return "Audio unavailable. Press Minus to disable and retry.";
    Mouse mouse;
    bool control = pin[0];
    bool visible = false, lost = false;
    if (control && !mouse.open(ip, pin)) return "Check PIN and --mouse on TCP 8091, or press L for view only";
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
        if (quit || (down & HidNpadButton_B)) return false;
        if (audio && (down & HidNpadButton_Minus)) output.muted = !output.muted;
        output.pump();
        if (control) {
            using namespace std::chrono;
            auto ms = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
            if (!mouse.update(visible ? sample(pad) : MouseInput{}, ms)) {
                lost = true;
                return false;
            }
        }
        return true;
    };
    auto draw = [&](const auto& jpeg) {
        if (!video.decode(jpeg)) return false;
        u32 stride;
        auto dst = static_cast<u32*>(framebufferBegin(&fb, &stride));
        video.render(dst, stride / sizeof(u32));
        framebufferEnd(&fb);
        visible = true;
        return true;
    };
    auto present = [&](const uint8_t* pixels) {
        u32 stride;
        auto dst = static_cast<uint8_t*>(framebufferBegin(&fb, &stride));
        for (int row = 0; row < 720; ++row)
            memcpy(dst + row * stride, pixels + row * 5120, 5120);
        framebufferEnd(&fb);
        visible = true;
    };
    auto status = h264 ? viewH264(ip, 8090, running, present, output.header())
                       : view(ip, 8090, running, draw, output.header());
    framebufferClose(&fb);
    if (!lost && visible && audio && !strcmp(status, "Stopped")) {
        if (output.failed) return "Audio output error. Reconnect or disable with Minus.";
        if (!output.received()) return "No audio received. Check --audio and UDP 8093.";
    }
    return lost ? "Mouse disconnected. Check host or press L for view only" : status;
}

int main() {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    hidInitializeTouchScreen();
    PadState pad;
    padInitializeDefault(&pad);
    bool network = R_SUCCEEDED(socketInitializeDefault());
    char ip[16]{};
    char pin[9]{};
    bool quit = false;
    bool h264 = true;
    bool audio = false;
    const char* status = network ? "Looking for computers..." : "Socket setup failed.";
    Discovery scan;
    int selected = -1;
    auto now = [] {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    };
    auto selectHost = [&](int index) {
        selected = index;
        const auto& host = scan.hosts[index];
        memset(pin, 0, sizeof(pin));
        snprintf(ip, sizeof(ip), "%s", host.ip.c_str());
        h264 = host.h264;
        status = host.mouse ? "A to connect. L for mouse PIN." : "A to connect. Host is view only.";
    };
    auto refresh = [&] {
        selected = -1;
        memset(pin, 0, sizeof(pin));
        ip[0] = 0;
        scan.start(randomGet64(), now());
        status = scan.failed ? "Search unavailable. Enter IP with X." : "Looking for computers...";
    };
    if (network) refresh();
    while (!quit) {
        consoleInit(nullptr);
        bool connectNow = false;
        while (true) {
            if (!appletMainLoop()) { quit = true; break; }
            padUpdate(&pad);
            auto down = padGetButtonsDown(&pad);
            if (down & HidNpadButton_Plus) { quit = true; break; }
            if (network && (down & HidNpadButton_R)) refresh();
            if (scan.searching()) {
                scan.tick(now());
                if (selected < 0 && !scan.hosts.empty()) selectHost(0);
                if (!scan.searching() && scan.hosts.empty())
                    status = scan.failed ? "Search failed. Enter IP with X." : "No hosts found. R to retry or X for manual IP.";
            }
            int count = int(scan.hosts.size());
            if (count && (down & (HidNpadButton_Up | HidNpadButton_Down))) {
                int delta = (down & HidNpadButton_Up) ? -1 : 1;
                selectHost(selected < 0 ? 0 : (selected + delta + count) % count);
            }
            if (down & HidNpadButton_Minus) {
                audio = !audio;
                status = audio ? "Host needs --audio. Minus mutes while viewing." : "Audio off";
            }
            if (down & HidNpadButton_Y) {
                h264 = !h264;
                status = "Video mode changed manually";
            }
            if (network && (down & HidNpadButton_L)) {
                if (pin[0]) {
                    memset(pin, 0, sizeof(pin));
                    status = "View only";
                } else if (!ip[0]) {
                    status = "Enter the computer IP with X first";
                } else {
                    scan.stop();
                    status = enterPin(pin) ? "PIN entered. Press A to connect" : "PIN cancelled";
                }
                padUpdate(&pad);
            } else if (network && (down & HidNpadButton_X)) {
                memset(pin, 0, sizeof(pin));
                scan.stop();
                if (edit(ip, sizeof(ip))) {
                    selected = -1;
                    status = "Manual IP. Check mode with Y.";
                } else status = "Cancelled or invalid IPv4 address";
                padUpdate(&pad);
            } else if (network && ip[0] && (down & HidNpadButton_A)) {
                scan.stop();
                connectNow = true;
                break;
            }
            printf("\x1b[2J\x1b[4;6H\x1b[36mSWITCH DISPLAY   /   0.5.0\x1b[0m"
                   "\x1b[8;6HComputer    %s : 8090"
                   "\x1b[11;6H%s"
                   "\x1b[14;6H[Y] Mode    %s"
                   "\x1b[16;6H[X] Edit IP       [A] Connect       [+] Exit"
                   "\x1b[18;6HPress B while viewing to disconnect."
                   "\x1b[21;6H[L] Mouse    %s"
                   "\x1b[23;6HTouch to click or drag. Left stick moves. Right stick scrolls."
                   "\x1b[25;6H[ZR] Left click / drag     [ZL] Right click",
                   ip[0] ? ip : "unset", status, h264 ? "H.264 / NVDEC" : "MJPEG",
                   pin[0] ? "PIN set (press L to clear)" : "Off (press L to enter PIN)");
            printf("\x1b[19;6H[-] Audio    %s", audio ? "On (Minus to mute while viewing)" : "Off");
            printf("\x1b[28;6H[R] Search    [Up/Down] Select    %s  %d found",
                   scan.searching() ? "Searching..." : "", count);
            int first = std::max(0, selected - 3);
            for (int i = first; i < std::min(count, first + 5); ++i) {
                const auto& host = scan.hosts[i];
                printf("\x1b[%d;6H%s %-28s  %-15s  %-5s  %s", 30+i-first,
                       selected == i ? ">" : " ", host.name.c_str(), host.ip.c_str(),
                       host.h264 ? "H.264" : "MJPEG", host.mouse ? "Mouse" : "View");
            }
            consoleUpdate(nullptr);
        }
        consoleExit(nullptr);
        if (connectNow) status = display(ip, pad, quit, h264, pin, audio);
    }
    scan.stop();
    if (network) socketExit();
    return 0;
}
