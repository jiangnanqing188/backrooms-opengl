#include "Png.h"

#include <zlib.h>

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

void putU32(std::vector<unsigned char>& b, std::uint32_t v) {
    b.push_back(static_cast<unsigned char>(v >> 24));
    b.push_back(static_cast<unsigned char>(v >> 16));
    b.push_back(static_cast<unsigned char>(v >> 8));
    b.push_back(static_cast<unsigned char>(v));
}

void putChunk(std::vector<unsigned char>& out, const char* type,
              const unsigned char* data, std::size_t len) {
    putU32(out, static_cast<std::uint32_t>(len));
    std::size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    if (len) out.insert(out.end(), data, data + len);
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, out.data() + start, static_cast<uInt>(4 + len));
    putU32(out, static_cast<std::uint32_t>(crc));
}

}  // namespace

bool writePngRGB(const std::string& path, const unsigned char* bottomUpRGB, int w, int h) {
    if (w <= 0 || h <= 0 || !bottomUpRGB) return false;

    std::vector<unsigned char> raw;
    raw.reserve(static_cast<std::size_t>(w * 3 + 1) * h);
    for (int y = h - 1; y >= 0; --y) {
        raw.push_back(0);  // filter type: None
        const unsigned char* row = bottomUpRGB + static_cast<std::size_t>(y) * w * 3;
        raw.insert(raw.end(), row, row + static_cast<std::size_t>(w) * 3);
    }

    uLongf bound = compressBound(static_cast<uLong>(raw.size()));
    std::vector<unsigned char> compressed(bound);
    if (compress2(compressed.data(), &bound, raw.data(), static_cast<uLong>(raw.size()),
                  Z_DEFAULT_COMPRESSION) != Z_OK)
        return false;
    compressed.resize(bound);

    unsigned char ihdr[13] = {0};
    auto u32 = [](unsigned char* p, std::uint32_t v) {
        p[0] = static_cast<unsigned char>(v >> 24);
        p[1] = static_cast<unsigned char>(v >> 16);
        p[2] = static_cast<unsigned char>(v >> 8);
        p[3] = static_cast<unsigned char>(v);
    };
    u32(ihdr, static_cast<std::uint32_t>(w));
    u32(ihdr + 4, static_cast<std::uint32_t>(h));
    ihdr[8] = 8;   // bit depth
    ihdr[9] = 2;   // truecolor RGB
    ihdr[10] = 0;  // deflate
    ihdr[11] = 0;  // adaptive filtering
    ihdr[12] = 0;  // no interlace

    const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    std::vector<unsigned char> out(sig, sig + 8);
    putChunk(out, "IHDR", ihdr, sizeof(ihdr));
    putChunk(out, "IDAT", compressed.data(), compressed.size());
    putChunk(out, "IEND", nullptr, 0);

    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}
