#pragma once

#include <string>
#include <vector>

namespace karaoke
{

struct LyricWord
{
    double time = 0.0;  // absolute seconds
    std::string text;   // UTF-8, may include trailing space
};

struct LyricLine
{
    double time = 0.0;  // absolute seconds
    std::string text;   // UTF-8, trimmed
    std::vector<LyricWord> words;  // empty unless enhanced LRC (<mm:ss.xx>) tags were used
};

struct Lyrics
{
    std::vector<LyricLine> lines;  // sorted by time
    // [offset:ms] tag converted to seconds. Per LRC spec a positive value makes lyrics appear earlier.
    double offsetSeconds = 0.0;
    std::string title;
    std::string artist;

    bool empty() const { return lines.empty(); }
};

/** Parses "mm:ss", "mm:ss.xx", "mm:ss.xxx" or "mm:ss:xx". Returns false if not a timestamp. */
bool parseTimestamp (const std::string& s, double& outSeconds);

/** Formats seconds as "mm:ss.xx". Negative values are clamped to 0. */
std::string formatTimestamp (double seconds);

/** Parses LRC text (standard + enhanced word tags). Unknown/malformed lines are ignored. */
Lyrics parseLrc (const std::string& text);

/** Serialises lyrics back to LRC text. */
std::string toLrc (const Lyrics& lyrics);

/** Returns true if the text contains at least one timestamped line. */
bool looksLikeLrc (const std::string& text);

} // namespace karaoke
