#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <setjmp.h>
#include <vector>
#include <jpeglib.h>

class Video {
    jpeg_decompress_struct decoder{};
    jpeg_error_mgr errors{};
    jmp_buf failure;
    std::vector<uint32_t> pixels;
    int width = 0, height = 0;

public:
    bool decode(const std::vector<uint8_t>& jpeg) {
        decoder.err = jpeg_std_error(&errors);
        decoder.client_data = this;
        errors.error_exit = [](j_common_ptr info) {
            longjmp(static_cast<Video*>(info->client_data)->failure, 1);
        };
        if (setjmp(failure)) {
            jpeg_destroy_decompress(&decoder);
            return false;
        }
        jpeg_create_decompress(&decoder);
        jpeg_mem_src(&decoder, jpeg.data(), jpeg.size());
        jpeg_read_header(&decoder, TRUE);
        if (decoder.image_width > 1920 || decoder.image_height > 1080 ||
            decoder.progressive_mode || jpeg_has_multiple_scans(&decoder)) {
            jpeg_destroy_decompress(&decoder);
            return false;
        }
        decoder.out_color_space = JCS_EXT_RGBA;
        decoder.do_fancy_upsampling = FALSE;
        jpeg_start_decompress(&decoder);
        width = decoder.output_width;
        height = decoder.output_height;
        pixels.resize(width * height);
        while (decoder.output_scanline < decoder.output_height) {
            JSAMPROW row = reinterpret_cast<JSAMPROW>(&pixels[decoder.output_scanline * width]);
            jpeg_read_scanlines(&decoder, &row, 1);
        }
        jpeg_finish_decompress(&decoder);
        jpeg_destroy_decompress(&decoder);
        return true;
    }

    void render(uint32_t* dst, int pitch) const {
        int w = std::min(1280, 720 * width / height);
        int h = std::min(720, 1280 * height / width);
        int x0 = (1280 - w) / 2, y0 = (720 - h) / 2;
        for (int y = 0; y < 720; ++y, dst += pitch) {
            if (w != 1280 || h != 720) std::fill_n(dst, 1280, 0xff000000u);
            if (y < y0 || y >= y0+h) continue;
            auto src = &pixels[(y-y0)*height/h*width];
            if (width == w) memcpy(dst+x0, src, w*sizeof(*dst));
            else for (int x = 0; x < w; ++x) dst[x0+x] = src[x*width/w];
        }
    }
};
