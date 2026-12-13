#pragma once
#include "stream.hpp"
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
#include <sys/socket.h>

struct Socket {
    int fd;
    ~Socket() { if (fd >= 0) close(fd); }
};

template<class Running, class Draw>
const char* view(const char* ip, unsigned port, Running running, Draw draw) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (!port || port > 65535 || inet_pton(AF_INET, ip, &addr.sin_addr) != 1)
        return "Invalid IPv4 address or port";
    Socket sock{socket(AF_INET, SOCK_STREAM, 0)};
    int fd = sock.fd;
    if (fd < 0 || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) return "Socket setup failed";
    pollfd p{fd, POLLOUT, 0};
    if (connect(fd, (sockaddr*)&addr, sizeof(addr)) < 0 && errno != EINPROGRESS)
        return "Connection failed";
    char request[128];
    int len = snprintf(request, sizeof(request),
        "GET /mjpeg HTTP/1.0\r\nHost: %s:%u\r\nConnection: close\r\n\r\n", ip, port);
    for (int sent = 0, ticks = 0; sent < len; ++ticks) {
        if (!running()) return "Stopped";
        if (ticks >= 100) return "Connection timed out";
        int ready = poll(&p, 1, 50);
        if (!ready) continue;
        if (ready < 0 || !(p.revents & POLLOUT)) return "Cannot reach host";
        int n = send(fd, request + sent, len - sent, 0);
        if (n <= 0) return "Request failed";
        sent += n;
    }
    p.events = POLLIN;
    Stream stream;
    std::vector<uint8_t> buffer(65536);
    int idle = 0;
    while (running()) {
        int ready = poll(&p, 1, 50);
        if (!ready) {
            if (++idle >= 200) return "No data for 10 seconds";
            continue;
        }
        if (ready < 0 || !(p.revents & POLLIN)) return "Disconnected";
        int n = recv(fd, buffer.data(), buffer.size(), 0);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) continue;
        if (n <= 0) return "Host closed stream";
        idle = 0;
        if (!stream.feed(buffer.data(), n, draw)) return "Invalid stream or JPEG (disable --tiles)";
    }
    return "Stopped";
}
