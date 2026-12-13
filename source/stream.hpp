#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Wire format emitted by host/switchdisplay.py /mjpeg.
class Stream {
    std::string header;
    std::vector<uint8_t> frame;
    size_t remaining = 0;
    bool response = true;

    bool parseHeader() {
        if (response) {
            response = false;
            return header.compare(0, 13, "HTTP/1.0 200 ") == 0 ||
                   header.compare(0, 13, "HTTP/1.1 200 ") == 0;
        }
        const std::string prefix = "--frame\r\nContent-Type: image/jpeg\r\nContent-Length: ";
        if (header.compare(0, prefix.size(), prefix)) return false;
        for (size_t i = prefix.size(); i < header.size() - 4; ++i) {
            if (header[i] < '0' || header[i] > '9') return false;
            remaining = remaining * 10 + (header[i] - '0');
            if (remaining > 4 * 1024 * 1024) return false;
        }
        frame.clear();
        return remaining > 0;
    }

public:
    template<class Consumer>
    bool feed(const uint8_t* data, size_t size, Consumer consume) {
        while (size) {
            if (remaining) {
                size_t n = size < remaining ? size : remaining;
                frame.insert(frame.end(), data, data + n);
                remaining -= n;
                data += n;
                size -= n;
                if (!remaining && !consume(frame)) return false;
            } else {
                header += *data++;
                --size;
                if (header.size() > 8192) return false;
                if (header == "\r\n") header.clear();
                if (header.size() >= 4 && !header.compare(header.size()-4, 4, "\r\n\r\n")) {
                    if (!parseHeader()) return false;
                    header.clear();
                }
            }
        }
        return true;
    }
};
