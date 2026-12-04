#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include "rimeplayer/rm_player.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace stb_utils {

using namespace NAMESPACE_RIME;

inline bool saveVideoFrameToFile(const RmVideoFrame& frame, const std::string& file_path,
    bool as_jpg = false, int jpg_quality = 90) {
    if (frame.empty() || !frame.is_cpu_memory_frame() || file_path.empty()) {
        return false;
    }

    const int width = frame.width();
    const int height = frame.height();
    if (width <= 0 || height <= 0) {
        return false;
    }

    const AVPixelFormat fmt = frame.format();
    const bool is_rgba = (fmt == AV_PIX_FMT_RGBA);
    const bool is_bgra = (fmt == AV_PIX_FMT_BGRA);
    if (!is_rgba && !is_bgra) {
        return false;
    }

    const uint8_t* src_data = static_cast<const uint8_t*>(frame.buffer());
    const int src_stride = frame.linesize(0);
    const int tight_stride = width * 4;
    if (!src_data || src_stride < tight_stride) {
        return false;
    }

    std::vector<uint8_t> rgba_buf(static_cast<size_t>(tight_stride) * height);

    for (int y = 0; y < height; ++y) {
        const uint8_t* src_row = src_data + static_cast<size_t>(y) * src_stride;
        uint8_t* dst_row = rgba_buf.data() + static_cast<size_t>(y) * tight_stride;

        if (is_rgba) {
            std::memcpy(dst_row, src_row, static_cast<size_t>(tight_stride));
        } else {
            // BGRA32 -> RGBA32：Swap B and R, and keeping G and A
            for (int x = 0; x < width; ++x) {
                const int idx = x * 4;
                dst_row[idx + 0] = src_row[idx + 2]; // R
                dst_row[idx + 1] = src_row[idx + 1]; // G
                dst_row[idx + 2] = src_row[idx + 0]; // B
                dst_row[idx + 3] = src_row[idx + 3]; // A
            }
        }
    }

    int ret = 0;
    if (as_jpg) {
        ret = stbi_write_jpg(file_path.c_str(), width, height, 4, rgba_buf.data(), jpg_quality);
    } else {
        ret = stbi_write_png(file_path.c_str(), width, height, 4, rgba_buf.data(), tight_stride);
    }
    return ret != 0;
}

}