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

template<class Running, class Feed>
const char* receiveStream(const char* ip, unsigned port, const char* path, Running running, Feed feed, const char* extra = "") {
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
    char request[192];
    int len = snprintf(request, sizeof(request),
        "GET /%s HTTP/1.0\r\nHost: %s:%u\r\n%sConnection: close\r\n\r\n", path, ip, port, extra);
    if (len <= 0 || size_t(len) >= sizeof(request)) return "Invalid request";
    for (int sent = 0, ticks = 0; sent < len; ++ticks) {
        if (!running()) return "Stopped";
        if (ticks >= 500) return "Connection timed out";
        int ready = poll(&p, 1, 10);
        if (!ready) continue;
        if (ready < 0 || !(p.revents & POLLOUT)) return "Cannot reach host";
        int n = send(fd, request + sent, len - sent, 0);
        if (n <= 0) return "Request failed";
        sent += n;
    }
    p.events = POLLIN;
    std::vector<uint8_t> buffer(65536);
    int idle = 0;
    while (running()) {
        int ready = poll(&p, 1, 10);
        if (!ready) {
            if (++idle >= 1000) return "No data for 10 seconds";
            continue;
        }
        if (ready < 0 || !(p.revents & POLLIN)) return "Disconnected";
        int n = recv(fd, buffer.data(), buffer.size(), 0);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) continue;
        if (n <= 0) return "Host closed stream";
        idle = 0;
        if (auto error = feed(buffer.data(), n)) return error;
    }
    return "Stopped";
}

template<class Running, class Draw>
const char* view(const char* ip, unsigned port, Running running, Draw draw, const char* extra = "") {
    Stream stream;
    return receiveStream(ip, port, "mjpeg", running, [&](const uint8_t* data, int n) {
        return stream.feed(data, n, draw) ? nullptr : "Invalid stream or JPEG (disable --tiles)";
    }, extra);
}
