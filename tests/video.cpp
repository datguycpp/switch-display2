#include "../source/video.hpp"
#include <cassert>
#include <cstdlib>

static std::vector<uint8_t> solid(int w, int h, bool progressive=false) {
    jpeg_compress_struct enc{};
    jpeg_error_mgr errors{};
    enc.err = jpeg_std_error(&errors);
    jpeg_create_compress(&enc);
    unsigned char* data = nullptr;
    unsigned long length = 0;
    jpeg_mem_dest(&enc, &data, &length);
    enc.image_width = w;
    enc.image_height = h;
    enc.input_components = 3;
    enc.in_color_space = JCS_RGB;
    jpeg_set_defaults(&enc);
    if (progressive) jpeg_simple_progression(&enc);
    jpeg_start_compress(&enc, TRUE);
    std::vector<uint8_t> line(w*3, 255);
    JSAMPROW row = line.data();
    while (enc.next_scanline < enc.image_height) jpeg_write_scanlines(&enc, &row, 1);
    jpeg_finish_compress(&enc);
    jpeg_destroy_compress(&enc);
    std::vector<uint8_t> out(data, data+length);
    free(data);
    return out;
}

int main() {
    Video video;
    assert(!video.decode(solid(1921, 2)));
    assert(!video.decode(solid(1, 1081)));
    assert(!video.decode(solid(32, 32, true)));
    const int pitch = 1312;
    for (int width : {640, 1280, 1920}) {
        assert(video.decode(solid(width, 720)));
        std::vector<uint32_t> screen(pitch * 720, 0);
        video.render(screen.data(), pitch);
        for (int y=0; y<720; ++y) {
            for (int x=0; x<pitch; ++x) {
                bool bar = (width==640 && (x<320 || x>=960)) ||
                           (width==1920 && (y<120 || y>=600));
                assert(screen[y*pitch+x] == (x>=1280 ? 0 : bar ? 0xff000000u : 0xffffffffu));
            }
        }
    }
}
