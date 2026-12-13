#include "RemoteJson.h"

#include <cmath>
#include <cstdio>
#include <sstream>

namespace karaoke
{

namespace
{
std::string num (double v)
{
    if (! std::isfinite (v)) v = 0.0;
    char buf[48];
    std::snprintf (buf, sizeof (buf), "%.3f", v);
    return buf;
}
} // namespace

std::string jsonEscape (const std::string& s)
{
    std::string out;
    out.reserve (s.size() + 8);
    for (const char ch : s)
    {
        const auto c = (unsigned char) ch;
        switch (c)
        {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20)
                {
                    char buf[8];
                    std::snprintf (buf, sizeof (buf), "\\u%04x", (unsigned) c);
                    out += buf;
                }
                else
                {
                    out += ch;  // UTF-8 bytes pass through unchanged
                }
        }
    }
    return out;
}

std::string makeLyricsJson (const Lyrics& lyrics, double userOffset, int version)
{
    std::ostringstream o;
    o << "{\"version\":" << version
      << ",\"offset\":" << num (lyrics.offsetSeconds + userOffset)
      << ",\"title\":\"" << jsonEscape (lyrics.title) << '"'
      << ",\"artist\":\"" << jsonEscape (lyrics.artist) << '"'
      << ",\"lines\":[";

    for (size_t i = 0; i < lyrics.lines.size(); ++i)
    {
        const auto& l = lyrics.lines[i];
        if (i) o << ',';
        o << "{\"t\":" << num (l.time) << ",\"text\":\"" << jsonEscape (l.text) << "\",\"words\":[";
        for (size_t w = 0; w < l.words.size(); ++w)
        {
            if (w) o << ',';
            o << "{\"t\":" << num (l.words[w].time) << ",\"text\":\"" << jsonEscape (l.words[w].text) << "\"}";
        }
        o << "]}";
    }
    o << "]}";
    return o.str();
}

std::string makeStateJson (double timeSeconds, bool playing, int version)
{
    return "{\"time\":" + num (timeSeconds) + ",\"playing\":" + (playing ? "true" : "false")
           + ",\"version\":" + std::to_string (version) + "}";
}

} // namespace karaoke
