#pragma once
#include "client.hpp"
#include <opus/opus.h>
#include <array>
#include <cstring>

class AudioReceiver {
    Socket udp{-1};
    in_addr peer{};
    OpusDecoder* decoder = nullptr;
    std::array<uint8_t,12> prefix{'S','D','O','1'};
    uint16_t expected = 0;
    bool started = false;
    std::string request;

public:
    using Samples = std::array<opus_int16, 960*2>;
    AudioReceiver() = default;
    AudioReceiver(const AudioReceiver&) = delete;
    AudioReceiver& operator=(const AudioReceiver&) = delete;
    ~AudioReceiver() { if (decoder) opus_decoder_destroy(decoder); }

    bool open(const char* ip, uint64_t token) {
        if (inet_pton(AF_INET, ip, &peer) != 1) return false;
        udp.fd = socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_port = htons(8093);
        if (udp.fd < 0 || fcntl(udp.fd, F_SETFL, O_NONBLOCK) < 0 ||
            bind(udp.fd, (sockaddr*)&local, sizeof(local)) < 0) return false;
        int error;
        decoder = opus_decoder_create(48000, 2, &error);
        if (!decoder) return false;
        for (int i = 0; i < 8; ++i) prefix[4+i] = uint8_t(token >> (56-i*8));
        char line[48];
        snprintf(line, sizeof(line), "X-Switch-Opus: %016llx\r\n", (unsigned long long)token);
        request = line;
        return true;
    }

    const char* header() const { return request.c_str(); }
    bool received() const { return started; }

    template<class Play>
    void packet(const uint8_t* data, int n, Play play) {
        if (n <= 14 || n > 1214 || memcmp(data, prefix.data(), prefix.size())) return;
        uint16_t seq = (uint16_t(data[12])<<8) | data[13];
        uint16_t gap = seq - expected;
        if (started && gap >= 0x8000) return; // late or duplicate
        if (opus_packet_get_nb_samples(data+14, n-14, 48000) != 960) return;
        Samples pcm;
        // Conceal one missed packet. Never queue long runs of stale sound.
        if (started && gap == 1 && opus_decode(decoder, nullptr, 0, pcm.data(), 960, 0) == 960)
            play(pcm);
        if (opus_decode(decoder, data+14, n-14, pcm.data(), 960, 0) != 960) return;
        started = true;
        expected = seq + 1;
        play(pcm);
    }

    template<class Play>
    void pump(Play play) {
        uint8_t data[1215];
        for (int i = 0; i < 8; ++i) {
            sockaddr_in from{};
            socklen_t len = sizeof(from);
            int n = recvfrom(udp.fd, data, sizeof(data), 0, (sockaddr*)&from, &len);
            if (n < 0) break;
            if (from.sin_addr.s_addr == peer.s_addr) packet(data, n, play);
        }
    }
};
