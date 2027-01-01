#include "platform.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

namespace vw {

static void appendU32BE(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
}

static void appendU32LE(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

static void appendU16LE(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

static uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
    static uint32_t table[256];
    static bool initialized = false;
    if (!initialized) {
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) {
                if (c & 1u) c = 0xEDB88320u ^ (c >> 1);
                else c >>= 1;
            }
            table[n] = c;
        }
        initialized = true;
    }
    for (size_t i = 0; i < len; ++i) {
        crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc;
}

static void writePNGChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t len) {
    appendU32BE(out, static_cast<uint32_t>(len));
    out.insert(out.end(), reinterpret_cast<const uint8_t*>(type), reinterpret_cast<const uint8_t*>(type) + 4);
    if (len > 0) {
        out.insert(out.end(), data, data + len);
    }
    uint32_t crc = 0xFFFFFFFFu;
    crc = crc32Update(crc, reinterpret_cast<const uint8_t*>(type), 4);
    if (len > 0) {
        crc = crc32Update(crc, data, len);
    }
    appendU32BE(out, crc ^ 0xFFFFFFFFu);
}

static uint32_t adler32(const uint8_t* data, size_t len) {
    uint32_t a = 1, b = 0;
    const uint32_t MOD = 65521;
    for (size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % MOD;
        b = (b + a) % MOD;
    }
    return (b << 16) | a;
}

bool savePNG(const std::string& path, int width, int height, const std::vector<uint8_t>& rgbaPixels) {
    if (width <= 0 || height <= 0) return false;
    size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    if (rgbaPixels.size() < expected) return false;

    // Build raw filtered scanlines (filter type 0 = None per row)
    size_t rowBytes = static_cast<size_t>(width) * 4u;
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(height) * (rowBytes + 1u));
    for (int y = 0; y < height; ++y) {
        raw.push_back(0u);
        const uint8_t* row = rgbaPixels.data() + static_cast<size_t>(y) * rowBytes;
        raw.insert(raw.end(), row, row + rowBytes);
    }

    // Wrap raw scanlines in valid zlib stored-DEFLATE stream
    std::vector<uint8_t> zlibData;
    zlibData.reserve(raw.size() + (raw.size() / 65535 + 2) * 5 + 8);
    zlibData.push_back(0x78u); // CMF: DEFLATE, 32K window
    zlibData.push_back(0x01u); // FLG: no dict, fastest, check bits ok ((0x78*256+0x01)%31==0)

    size_t offset = 0;
    while (offset < raw.size()) {
        size_t chunk = raw.size() - offset;
        if (chunk > 65535u) chunk = 65535u;
        bool isLast = (offset + chunk == raw.size());
        zlibData.push_back(isLast ? 0x01u : 0x00u);
        uint16_t len16 = static_cast<uint16_t>(chunk);
        uint16_t nlen16 = static_cast<uint16_t>(~len16);
        appendU16LE(zlibData, len16);
        appendU16LE(zlibData, nlen16);
        zlibData.insert(zlibData.end(), raw.begin() + static_cast<ptrdiff_t>(offset),
                        raw.begin() + static_cast<ptrdiff_t>(offset + chunk));
        offset += chunk;
    }
    appendU32BE(zlibData, adler32(raw.data(), raw.size()));

    std::vector<uint8_t> png;
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    png.insert(png.end(), sig, sig + 8);

    std::vector<uint8_t> ihdr;
    appendU32BE(ihdr, static_cast<uint32_t>(width));
    appendU32BE(ihdr, static_cast<uint32_t>(height));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(6); // color type RGBA
    ihdr.push_back(0); // compression
    ihdr.push_back(0); // filter
    ihdr.push_back(0); // interlace
    writePNGChunk(png, "IHDR", ihdr.data(), ihdr.size());
    writePNGChunk(png, "IDAT", zlibData.data(), zlibData.size());
    writePNGChunk(png, "IEND", nullptr, 0);

    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return f.good();
}

bool saveBMP(const std::string& path, int width, int height, const std::vector<uint8_t>& rgbaPixels) {
    if (width <= 0 || height <= 0) return false;
    size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    if (rgbaPixels.size() < expected) return false;

    uint32_t dataSize = static_cast<uint32_t>(width) * static_cast<uint32_t>(height) * 3u;
    uint32_t rowStride = ((static_cast<uint32_t>(width) * 3u) + 3u) & ~3u;
    dataSize = rowStride * static_cast<uint32_t>(height);

    std::vector<uint8_t> out;
    out.reserve(54u + dataSize);
    out.push_back('B');
    out.push_back('M');
    appendU32LE(out, 54u + dataSize);
    appendU32LE(out, 0u);
    appendU32LE(out, 54u);
    appendU32LE(out, 40u);
    appendU32LE(out, static_cast<uint32_t>(width));
    appendU32LE(out, static_cast<uint32_t>(height));
    appendU16LE(out, 1u);
    appendU16LE(out, 24u);
    appendU32LE(out, 0u);
    appendU32LE(out, dataSize);
    appendU32LE(out, 2835u);
    appendU32LE(out, 2835u);
    appendU32LE(out, 0u);
    appendU32LE(out, 0u);

    std::vector<uint8_t> row(rowStride, 0);
    for (int y = height - 1; y >= 0; --y) {
        for (int x = 0; x < width; ++x) {
            size_t si = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4u;
            row[static_cast<size_t>(x) * 3u + 0u] = rgbaPixels[si + 2u];
            row[static_cast<size_t>(x) * 3u + 1u] = rgbaPixels[si + 1u];
            row[static_cast<size_t>(x) * 3u + 2u] = rgbaPixels[si + 0u];
        }
        out.insert(out.end(), row.begin(), row.end());
    }

    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    return f.good();
}

} // namespace vw
