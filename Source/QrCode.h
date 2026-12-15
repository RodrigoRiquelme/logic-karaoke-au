#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace karaoke
{

/**
 * Minimal QR Code encoder (ISO/IEC 18004, Byte mode, Error Correction Level L, Versions 1..6, up to 134 bytes).
 * Enough for local-network URLs like "http://192.168.88.33:8765" with zero external dependencies.
 */
struct QrCode
{
    int size = 0;                 // width and height in modules (e.g. 21, 25, 29...)
    std::vector<uint8_t> modules; // row-major: 1 = dark, 0 = light

    bool empty() const { return size == 0; }
    bool at (int x, int y) const { return x >= 0 && y >= 0 && x < size && y < size && modules[(size_t) (y * size + x)] != 0; }
};

/** Encodes a UTF-8 / ASCII string (1..134 bytes) as a QR code. Returns an empty QrCode if out of range. */
QrCode encodeQr (const std::string& text);

} // namespace karaoke
