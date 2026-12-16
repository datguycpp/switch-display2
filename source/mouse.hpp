#pragma once
#include "client.hpp"
#include <algorithm>
#include <cmath>
#include <netinet/tcp.h>

struct MouseInput {
    int stickX = 0, stickY = 0, wheelY = 0;
    bool left = false, right = false;
    int touches = 0, x = 0, y = 0;
};

class Mouse {
    Socket socketHandle{-1};
    double carryX = 0, carryY = 0, carryWheel = 0;
    int lastFlags = 0, lastX = 0, lastY = 0;
    long long lastTick = -1, lastSent = -1;
    bool ignoreTouches = false;

    static int axis(int value, double rate, double& carry) {
        double amount = (std::abs(value) - 5000.0) / 27768.0;
        if (amount <= 0) {
            carry = 0;
            return 0;
        }
        carry += std::copysign(amount * amount * rate, value);
        int steps = int(carry);
        carry -= steps;
        return steps;
    }

public:
    Mouse() = default;
    Mouse(const Mouse&) = delete;
    Mouse& operator=(const Mouse&) = delete;

    bool open(const char* ip, const char* pin, unsigned port = 8091) {
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) return false;
        int fd = socketHandle.fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0 || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) return false;
        int on = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
        if (connect(fd, (sockaddr*)&addr, sizeof(addr)) < 0 && errno != EINPROGRESS)
            return false;
        pollfd p{fd, POLLOUT, 0};
        if (poll(&p, 1, 2000) <= 0 || (p.revents & (POLLERR|POLLHUP)) ||
            send(fd, pin, 8, 0) != 8) return false;
        p.events = POLLIN;
        char ok;
        return poll(&p, 1, 2000) > 0 && recv(fd, &ok, 1, 0) == 1 && ok == 'K';
    }

    bool update(MouseInput in, long long ms) {
        int fd = socketHandle.fd;
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, 0) != 0) return false;
        double dt = lastTick < 0 ? 0 : std::min(0.08, (ms-lastTick)/1000.0);
        lastTick = ms;
        // Suppress remaining fingers until the whole multi-touch gesture ends.
        if (in.touches > 1) ignoreTouches = true;
        if (!in.touches) ignoreTouches = false;
        bool touch = in.touches == 1 && !ignoreTouches;
        int flags = touch ? 5 : in.touches ? 0 : in.left ? 1 : in.right ? 2 : 0;
        int x = touch ? std::clamp(in.x, 0, 1279) : axis(in.stickX, dt*1100, carryX);
        int y = touch ? std::clamp(in.y, 0, 719) : axis(-in.stickY, dt*1100, carryY);
        int wheel = in.touches ? 0 : axis(in.wheelY, dt*16, carryWheel);
        bool moved = touch ? x != lastX || y != lastY : x || y;
        if (!moved && !wheel && flags == lastFlags && lastSent >= 0 && ms-lastSent < 300)
            return true;
        lastX = x;
        lastY = y;
        lastFlags = flags;
        lastSent = ms;
        uint8_t report[] = {uint8_t(uint16_t(x)>>8), uint8_t(x),
                            uint8_t(uint16_t(y)>>8), uint8_t(y), uint8_t(flags), uint8_t(wheel)};
        return send(fd, report, sizeof(report), 0) == sizeof(report);
    }
};
