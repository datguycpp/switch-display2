#include "../source/stream.hpp"
#include <cassert>
#include <algorithm>

int main() {
    std::string ok = "HTTP/1.0 200 OK\r\nServer: Test\r\n\r\n";
    std::string part = "--frame\r\nContent-Type: image/jpeg\r\nContent-Length: ";
    auto packet = part + "4\r\n\r\n" + std::string("a\0bc",4) + "\r\n";
    auto wire = ok + packet + packet;
    int count = 0;
    auto receive = [&](const std::vector<uint8_t>& frame) {
        ++count;
        return frame == std::vector<uint8_t>{'a',0,'b','c'};
    };
    for (size_t chunk = 1; chunk <= wire.size(); ++chunk) {
        Stream stream;
        count = 0;
        for (size_t i = 0; i < wire.size(); i += chunk)
            assert(stream.feed((const uint8_t*)wire.data()+i, std::min(chunk,wire.size()-i), receive));
        assert(count == 2);
    }
    for (std::string bad : {"HTTP/1.1 503 Busy", "HTTP/1.1 302 Found"}) {
        bad += "\r\n\r\n";
        assert(!Stream().feed((const uint8_t*)bad.data(),bad.size(),receive));
    }
    for (std::string length : {"0","-1","4194305","12x", ""}) {
        auto bad = ok + part + length + "\r\n\r\n";
        assert(!Stream().feed((const uint8_t*)bad.data(),bad.size(),receive));
    }
}
