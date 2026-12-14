#include "LrcParser.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace karaoke
{

namespace
{
bool isDigit (char c) { return c >= '0' && c <= '9'; }

std::string trim (const std::string& s)
{
    const auto isSpace = [] (unsigned char c) { return std::isspace (c) != 0; };
    auto b = std::find_if_not (s.begin(), s.end(), isSpace);
    auto e = std::find_if_not (s.rbegin(), s.rend(), isSpace).base();
    return b < e ? std::string (b, e) : std::string();
}

std::string toLower (std::string s)
{
    std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    return s;
}

std::vector<std::string> splitLines (const std::string& text)
{
    std::vector<std::string> out;
    std::string cur;
    for (char c : text)
    {
        if (c == '\n') { out.push_back (cur); cur.clear(); }
        else if (c != '\r') cur += c;
    }
    out.push_back (cur);
    return out;
}

/** Parses an optionally signed integer; returns false on garbage. */
bool parseInt (const std::string& s, long& out)
{
    const auto t = trim (s);
    if (t.empty()) return false;
    size_t i = 0;
    bool neg = false;
    if (t[0] == '+' || t[0] == '-') { neg = t[0] == '-'; i = 1; }
    if (i >= t.size()) return false;
    long v = 0;
    for (; i < t.size(); ++i)
    {
        if (! isDigit (t[i])) return false;
        v = v * 10 + (t[i] - '0');
    }
    out = neg ? -v : v;
    return true;
}

std::vector<LyricWord> parseWords (const std::string& body, double lineTime, std::string& plainOut, bool& hadTags)
{
    std::vector<LyricWord> words;
    hadTags = false;
    double curTime = lineTime;
    std::string cur;
    size_t i = 0;

    while (i < body.size())
    {
        if (body[i] == '<')
        {
            const auto close = body.find ('>', i);
            double t = 0.0;
            if (close != std::string::npos && parseTimestamp (body.substr (i + 1, close - i - 1), t))
            {
                if (! trim (cur).empty())
                    words.push_back ({ curTime, cur });
                cur.clear();
                curTime = t;
                hadTags = true;
                i = close + 1;
                continue;
            }
        }
        cur += body[i];
        plainOut += body[i];
        ++i;
    }

    if (! trim (cur).empty())
        words.push_back ({ curTime, cur });

    if (! hadTags)
        words.clear();
    return words;
}
} // namespace

bool parseTimestamp (const std::string& raw, double& outSeconds)
{
    const auto s = trim (raw);
    const auto colon = s.find (':');
    if (colon == std::string::npos || colon == 0)
        return false;

    long minutes = 0;
    for (size_t i = 0; i < colon; ++i)
    {
        if (! isDigit (s[i])) return false;
        minutes = minutes * 10 + (s[i] - '0');
    }

    size_t i = colon + 1;
    if (i >= s.size() || ! isDigit (s[i]))
        return false;

    long secs = 0;
    while (i < s.size() && isDigit (s[i]))
        secs = secs * 10 + (s[i++] - '0');

    double frac = 0.0;
    if (i < s.size())
    {
        if (s[i] != '.' && s[i] != ':') return false;
        ++i;
        double scale = 0.1;
        bool any = false;
        while (i < s.size() && isDigit (s[i]))
        {
            frac += (s[i++] - '0') * scale;
            scale *= 0.1;
            any = true;
        }
        if (! any || i != s.size()) return false;
    }

    outSeconds = (double) minutes * 60.0 + (double) secs + frac;
    return true;
}

std::string formatTimestamp (double seconds)
{
    if (! (seconds > 0.0)) seconds = 0.0;
    const long long centis = std::llround (seconds * 100.0);
    char buf[32];
    std::snprintf (buf, sizeof (buf), "%02lld:%02lld.%02lld",
                   centis / 6000, (centis / 100) % 60, centis % 100);
    return buf;
}

Lyrics parseLrc (const std::string& text)
{
    Lyrics result;

    for (const auto& line : splitLines (text))
    {
        std::vector<double> times;
        size_t pos = 0;

        while (pos < line.size() && line[pos] == '[')
        {
            const auto close = line.find (']', pos);
            if (close == std::string::npos) break;

            const auto tag = line.substr (pos + 1, close - pos - 1);
            double t = 0.0;
            if (parseTimestamp (tag, t))
            {
                times.push_back (t);
            }
            else
            {
                const auto c = tag.find (':');
                if (c != std::string::npos)
                {
                    const auto key = toLower (trim (tag.substr (0, c)));
                    const auto value = trim (tag.substr (c + 1));
                    long ms = 0;
                    if (key == "offset" && parseInt (value, ms)) result.offsetSeconds = (double) ms / 1000.0;
                    else if (key == "ti") result.title = value;
                    else if (key == "ar") result.artist = value;
                }
            }
            pos = close + 1;
        }

        if (times.empty())
            continue;

        const auto body = line.substr (pos);
        std::string plain;
        bool hadTags = false;
        const auto words = parseWords (body, times.front(), plain, hadTags);
        const auto lineText = trim (plain);

        for (const auto t : times)
        {
            LyricLine l;
            l.time = t;
            l.text = lineText;
            l.words = words;
            const double delta = t - times.front();
            for (auto& w : l.words) w.time += delta;
            result.lines.push_back (std::move (l));
        }
    }

    std::stable_sort (result.lines.begin(), result.lines.end(),
                      [] (const LyricLine& a, const LyricLine& b) { return a.time < b.time; });
    return result;
}

std::string toLrc (const Lyrics& lyrics)
{
    std::ostringstream out;
    if (! lyrics.title.empty())  out << "[ti:" << lyrics.title << "]\n";
    if (! lyrics.artist.empty()) out << "[ar:" << lyrics.artist << "]\n";
    if (lyrics.offsetSeconds != 0.0) out << "[offset:" << std::llround (lyrics.offsetSeconds * 1000.0) << "]\n";

    for (const auto& l : lyrics.lines)
    {
        out << '[' << formatTimestamp (l.time) << ']';
        if (l.words.empty())
        {
            out << l.text;
        }
        else
        {
            for (const auto& w : l.words)
                out << '<' << formatTimestamp (w.time) << '>' << w.text;
        }
        out << '\n';
    }
    return out.str();
}

bool looksLikeLrc (const std::string& text)
{
    return ! parseLrc (text).empty();
}

std::string stampLineAt (const std::string& text, size_t bytePos, double seconds, size_t& outBytePos)
{
    bytePos = std::min (bytePos, text.size());
    size_t lineStart = text.rfind ('\n', bytePos > 0 ? bytePos - 1 : 0);
    lineStart = (bytePos == 0 || lineStart == std::string::npos) ? 0 : lineStart + 1;

    const std::string tag = "[" + formatTimestamp (seconds) + "]";

    // Check if the line starts with a valid [mm:ss...] timestamp.
    size_t replaceLen = 0;
    if (lineStart < text.size() && text[lineStart] == '[')
    {
        const auto close = text.find (']', lineStart);
        double dummy = 0.0;
        if (close != std::string::npos && parseTimestamp (text.substr (lineStart + 1, close - lineStart - 1), dummy))
            replaceLen = close - lineStart + 1;
    }

    std::string out = text;
    out.replace (lineStart, replaceLen, tag);

    if (bytePos <= lineStart + replaceLen)
        outBytePos = lineStart + tag.size();
    else
        outBytePos = bytePos + tag.size() - replaceLen;
    return out;
}

std::string insertTimedLineAt (const std::string& text, size_t bytePos, double seconds, size_t& outBytePos)
{
    bytePos = std::min (bytePos, text.size());
    size_t lineStart = text.rfind ('\n', bytePos > 0 ? bytePos - 1 : 0);
    lineStart = (bytePos == 0 || lineStart == std::string::npos) ? 0 : lineStart + 1;
    size_t lineEnd = text.find ('\n', lineStart);
    if (lineEnd == std::string::npos) lineEnd = text.size();

    const std::string tag = "[" + formatTimestamp (seconds) + "]";
    std::string out = text;

    if (trim (text.substr (lineStart, lineEnd - lineStart)).empty())
    {
        out.replace (lineStart, lineEnd - lineStart, tag);
        outBytePos = lineStart + tag.size();
    }
    else
    {
        const std::string ins = "\n" + tag;
        out.insert (lineEnd, ins);
        outBytePos = lineEnd + ins.size();
    }
    return out;
}

size_t findLineOffsetAtTime (const std::string& text, double lyricSeconds)
{
    size_t bestOffset = 0;
    double bestTime = -1.0;
    size_t pos = 0;

    while (pos < text.size())
    {
        size_t end = text.find ('\n', pos);
        if (end == std::string::npos) end = text.size();

        if (text[pos] == '[')
        {
            const auto close = text.find (']', pos);
            double t = 0.0;
            if (close != std::string::npos && close < end && parseTimestamp (text.substr (pos + 1, close - pos - 1), t))
            {
                if (t <= lyricSeconds && t >= bestTime)
                {
                    bestTime = t;
                    bestOffset = pos;
                }
            }
        }
        pos = end < text.size() ? end + 1 : text.size();
    }
    return bestOffset;
}

} // namespace karaoke
