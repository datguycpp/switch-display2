#pragma once
#include "client.hpp"
#include <cstring>

struct Computer {
    std::string ip, name;
    bool h264, mouse;
};

class Discovery {
    Socket udp{-1};
    sockaddr_in target{};
    std::string probe, prefix;
    long long started = 0;
    int attempts = 0;

public:
    std::vector<Computer> hosts;
    bool failed = false;
    Discovery() = default;
    Discovery(const Discovery&) = delete;
    Discovery& operator=(const Discovery&) = delete;
    ~Discovery() = default;

    bool searching() const { return udp.fd >= 0; }

    void stop() {
        if (searching()) close(udp.fd);
        udp.fd = -1;
    }

    void start(uint64_t nonce, long long now, uint32_t address = INADDR_BROADCAST,
               unsigned port = 8092) {
        stop();
        hosts.clear();
        failed = false;
        started = now;
        attempts = 0;
        char token[17];
        snprintf(token, sizeof(token), "%016llx", (unsigned long long)nonce);
        probe = std::string("SD2?1 ") + token;
        prefix = std::string("SD2!1 ") + token + " ";
        target.sin_family = AF_INET;
        target.sin_addr.s_addr = htonl(address);
        target.sin_port = htons(port);
        udp.fd = socket(AF_INET, SOCK_DGRAM, 0);
        int on = 1;
        if (udp.fd < 0 || fcntl(udp.fd, F_SETFL, O_NONBLOCK) < 0 ||
            setsockopt(udp.fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on)) < 0) {
            failed = true;
            stop();
        }
    }

    void acceptReply(const std::string& msg, const std::string& ip) {
        size_t i = prefix.size();
        if (!searching() || hosts.size() >= 16 || msg.size() < i+5 || msg.size() > i+32 ||
            msg.compare(0, i, prefix) || (msg[i]!='H' && msg[i]!='J') ||
            msg[i+1]!=' ' || (msg[i+2]!='0' && msg[i+2]!='1') || msg[i+3]!=' ') return;
        auto name = msg.substr(i+4);
        if (name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._-")
            != std::string::npos || name.find_first_not_of(' ') == std::string::npos) return;
        for (auto& host : hosts) if (host.ip == ip) return;
        hosts.push_back({ip, name, msg[i]=='H', msg[i+2]=='1'});
    }

    void tick(long long now) {
        if (!searching()) return;
        if (now-started >= 3000) { stop(); return; }
        if (attempts < 3 && now-started >= attempts*850) {
            auto sent = sendto(udp.fd, probe.data(), probe.size(), 0,
                               (sockaddr*)&target, sizeof(target));
            failed = sent < 0;
            ++attempts;
        }
        for (int n = 0; n < 16; ++n) {
            sockaddr_in peer{};
            socklen_t len = sizeof(peer);
            char data[96], ip[INET_ADDRSTRLEN];
            auto size = recvfrom(udp.fd, data, sizeof(data), 0, (sockaddr*)&peer, &len);
            if (size < 0) break;
            if (peer.sin_port != target.sin_port || peer.sin_family != AF_INET ||
                !inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip))) continue;
            acceptReply(std::string(data, size), ip);
        }
    }
};
