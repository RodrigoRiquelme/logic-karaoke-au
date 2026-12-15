#include "QrCode.h"

#include <algorithm>
#include <array>
#include <limits>

namespace karaoke
{

namespace
{

// Version 1..6, Error Correction Level L (all single-block! No block interleaving needed).
// Spec table (ISO/IEC 18004): total codewords, EC codewords, data codewords, max byte-mode payload, alignment center (0 = none).
struct VersionInfo
{
    int version;
    int size;
    int dataCodewords;
    int ecCodewords;
    int maxBytes;
    int alignPos;  // Versions 2..6 have a single alignment pattern at (alignPos, alignPos)
};

constexpr VersionInfo kVersions[] = {
    { 1, 21,  19,  7,  17,  0 },
    { 2, 25,  34, 10,  32, 18 },
    { 3, 29,  55, 15,  53, 22 },
    { 4, 33,  80, 20,  78, 26 },
    { 5, 37, 108, 26, 106, 30 },
    { 6, 41, 136, 18, 134, 34 },  // Note: V6-L has 2 blocks (68 data + 18 EC each); handled below
};

// GF(256) multiplication with primitive polynomial x^8 + x^4 + x^3 + x^2 + 1 (0x11d).
uint8_t gfMul (uint8_t a, uint8_t b)
{
    uint8_t r = 0;
    for (int i = 0; i < 8; ++i)
    {
        if (b & 1) r ^= a;
        const bool hi = (a & 0x80) != 0;
        a <<= 1;
        if (hi) a ^= 0x1d;
        b >>= 1;
    }
    return r;
}

std::vector<uint8_t> rsGenerator (int degree)
{
    std::vector<uint8_t> g { 1 };
    uint8_t root = 1;
    for (int i = 0; i < degree; ++i)
    {
        std::vector<uint8_t> next (g.size() + 1, 0);
        for (size_t j = 0; j < g.size(); ++j)
        {
            next[j] ^= g[j];
            next[j + 1] ^= gfMul (g[j], root);
        }
        g = std::move (next);
        root = gfMul (root, 2);
    }
    return g;
}

std::vector<uint8_t> rsRemainder (const uint8_t* data, size_t len, int ecCount)
{
    const auto gen = rsGenerator (ecCount);
    std::vector<uint8_t> rem ((size_t) ecCount, 0);
    for (size_t i = 0; i < len; ++i)
    {
        const uint8_t factor = data[i] ^ rem[0];
        rem.erase (rem.begin());
        rem.push_back (0);
        for (size_t j = 0; j < rem.size(); ++j)
            rem[j] ^= gfMul (gen[j + 1], factor);
    }
    return rem;
}

void pushBits (std::vector<uint8_t>& buf, int& bitCount, uint32_t value, int nBits)
{
    for (int i = nBits - 1; i >= 0; --i)
    {
        if ((bitCount & 7) == 0) buf.push_back (0);
        if ((value >> i) & 1u)
            buf.back() |= (uint8_t) (1u << (7 - (bitCount & 7)));
        ++bitCount;
    }
}

bool maskBit (int mask, int x, int y)
{
    switch (mask)
    {
        case 0: return ((x + y) % 2) == 0;
        case 1: return (y % 2) == 0;
        case 2: return (x % 3) == 0;
        case 3: return ((x + y) % 3) == 0;
        case 4: return (((y / 2) + (x / 3)) % 2) == 0;
        case 5: return ((x * y) % 2 + (x * y) % 3) == 0;
        case 6: return (((x * y) % 2 + (x * y) % 3) % 2) == 0;
        default: return (((x + y) % 2 + (x * y) % 3) % 2) == 0;
    }
}

// 15-bit BCH format string for EC level L (bits 01) + 3-bit mask.
uint16_t formatBits (int mask)
{
    const uint32_t data = (0x01u << 3) | (uint32_t) mask;  // 01 = Level L
    uint32_t rem = data << 10;
    for (int i = 14; i >= 10; --i)
        if (rem & (1u << i)) rem ^= 0x537u << (i - 10);
    return (uint16_t) (((data << 10) | rem) ^ 0x5412u);
}

int penaltyScore (const std::vector<uint8_t>& m, int n)
{
    int score = 0;
    auto get = [&] (int x, int y) { return m[(size_t) (y * n + x)] != 0; };

    // Rule 1: runs of >= 5 identical modules in rows/columns
    for (int y = 0; y < n; ++y)
    {
        int runR = 1, runC = 1;
        for (int x = 1; x < n; ++x)
        {
            if (get (x, y) == get (x - 1, y)) { if (++runR == 5) score += 3; else if (runR > 5) score += 1; }
            else runR = 1;

            if (get (y, x) == get (y, x - 1)) { if (++runC == 5) score += 3; else if (runC > 5) score += 1; }
            else runC = 1;
        }
    }

    // Rule 2: 2x2 blocks of identical color
    for (int y = 0; y < n - 1; ++y)
        for (int x = 0; x < n - 1; ++x)
        {
            const bool c = get (x, y);
            if (c == get (x + 1, y) && c == get (x, y + 1) && c == get (x + 1, y + 1))
                score += 3;
        }

    // Rule 4: dark/light balance
    int dark = 0;
    for (uint8_t v : m) if (v) ++dark;
    const int k = std::abs (dark * 20 - n * n * 10) / (n * n);
    score += k * 10;
    return score;
}

} // namespace

QrCode encodeQr (const std::string& text)
{
    if (text.empty()) return {};

    const VersionInfo* info = nullptr;
    for (const auto& v : kVersions)
    {
        if ((int) text.size() <= v.maxBytes) { info = &v; break; }
    }
    if (info == nullptr) return {};

    // 1. Encode Byte-mode data stream
    std::vector<uint8_t> data;
    int bits = 0;
    pushBits (data, bits, 0x4u, 4);                      // Byte mode indicator
    pushBits (data, bits, (uint32_t) text.size(), 8);    // Character count (8 bits for V1..V9)
    for (unsigned char c : text) pushBits (data, bits, c, 8);

    const int capacityBits = info->dataCodewords * 8;
    const int termBits = std::min (4, capacityBits - bits);
    if (termBits > 0) pushBits (data, bits, 0, termBits);
    if ((bits & 7) != 0) pushBits (data, bits, 0, 8 - (bits & 7));

    constexpr uint8_t kPad[2] = { 0xEC, 0x11 };
    for (int p = 0; (int) data.size() < info->dataCodewords; ++p)
        data.push_back (kPad[p & 1]);

    // 2. Append Reed-Solomon EC codewords (V1..V5: 1 block; V6-L: 2 blocks of 68 data + 18 EC)
    std::vector<uint8_t> codewords;
    if (info->version <= 5)
    {
        codewords = data;
        const auto ec = rsRemainder (data.data(), data.size(), info->ecCodewords);
        codewords.insert (codewords.end(), ec.begin(), ec.end());
    }
    else
    {
        const size_t half = data.size() / 2;
        const auto ec0 = rsRemainder (data.data(), half, info->ecCodewords);
        const auto ec1 = rsRemainder (data.data() + half, half, info->ecCodewords);
        for (size_t i = 0; i < half; ++i) { codewords.push_back (data[i]); codewords.push_back (data[half + i]); }
        for (size_t i = 0; i < ec0.size(); ++i) { codewords.push_back (ec0[i]); codewords.push_back (ec1[i]); }
    }

    // 3. Place function patterns (finder, separators, timing, alignment, dark module, format reserve)
    const int n = info->size;
    std::vector<uint8_t> base ((size_t) (n * n), 0);
    std::vector<uint8_t> isFunc ((size_t) (n * n), 0);
    auto setFunc = [&] (int x, int y, bool dark)
    {
        if (x < 0 || y < 0 || x >= n || y >= n) return;
        base[(size_t) (y * n + x)] = dark ? 1 : 0;
        isFunc[(size_t) (y * n + x)] = 1;
    };

    auto drawFinder = [&] (int cx, int cy)
    {
        for (int dy = -4; dy <= 4; ++dy)
            for (int dx = -4; dx <= 4; ++dx)
            {
                const int d = std::max (std::abs (dx), std::abs (dy));
                setFunc (cx + dx, cy + dy, d != 2 && d != 4);
            }
    };
    drawFinder (3, 3);
    drawFinder (n - 4, 3);
    drawFinder (3, n - 4);

    for (int i = 0; i < n; ++i)
    {
        if (! isFunc[(size_t) (6 * n + i)]) setFunc (i, 6, (i % 2) == 0);
        if (! isFunc[(size_t) (i * n + 6)]) setFunc (6, i, (i % 2) == 0);
    }

    if (info->alignPos > 0)
    {
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                setFunc (info->alignPos + dx, info->alignPos + dy, std::max (std::abs (dx), std::abs (dy)) != 1);
    }

    // Reserve format information areas + dark module
    for (int i = 0; i <= 8; ++i)
    {
        if (! isFunc[(size_t) (8 * n + i)]) setFunc (i, 8, false);
        if (! isFunc[(size_t) (i * n + 8)]) setFunc (8, i, false);
    }
    for (int i = 0; i < 8; ++i)
    {
        setFunc (n - 1 - i, 8, false);
        setFunc (8, n - 1 - i, false);
    }
    setFunc (8, n - 8, true);  // always-dark module

    // 4. Place data + EC bits in zigzag columns (right to left, skipping col 6)
    size_t bitIdx = 0;
    const size_t totalBits = codewords.size() * 8;
    for (int right = n - 1; right >= 1; right -= 2)
    {
        if (right == 6) right = 5;
        for (int vert = 0; vert < n; ++vert)
        {
            const bool upward = (((right + 1) & 2) == 0);
            const int y = upward ? (n - 1 - vert) : vert;
            for (int j = 0; j < 2; ++j)
            {
                const int x = right - j;
                if (isFunc[(size_t) (y * n + x)]) continue;
                bool dark = false;
                if (bitIdx < totalBits)
                {
                    dark = ((codewords[bitIdx >> 3] >> (7 - (bitIdx & 7))) & 1u) != 0;
                    ++bitIdx;
                }
                base[(size_t) (y * n + x)] = dark ? 1 : 0;
            }
        }
    }

    // 5. Try all 8 masks, write format bits, pick lowest penalty
    int bestScore = std::numeric_limits<int>::max();
    QrCode best;
    best.size = n;

    for (int mask = 0; mask < 8; ++mask)
    {
        auto m = base;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                if (! isFunc[(size_t) (y * n + x)] && maskBit (mask, x, y))
                    m[(size_t) (y * n + x)] ^= 1u;

        const uint16_t fmt = formatBits (mask);
        auto setFmt = [&] (int x, int y, int bit) { m[(size_t) (y * n + x)] = (uint8_t) ((fmt >> bit) & 1u); };

        // First copy around top-left finder
        for (int i = 0; i <= 5; ++i) setFmt (8, i, i);
        setFmt (8, 7, 6);
        setFmt (8, 8, 7);
        setFmt (7, 8, 8);
        for (int i = 9; i < 15; ++i) setFmt (14 - i, 8, i);

        // Second copy split between top-right and bottom-left
        for (int i = 0; i < 8; ++i) setFmt (n - 1 - i, 8, i);
        for (int i = 8; i < 15; ++i) setFmt (8, n - 15 + i, i);

        const int s = penaltyScore (m, n);
        if (s < bestScore)
        {
            bestScore = s;
            best.modules = std::move (m);
        }
    }
    return best;
}

} // namespace karaoke
