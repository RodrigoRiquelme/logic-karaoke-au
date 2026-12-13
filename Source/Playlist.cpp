#include "Playlist.h"

#include <algorithm>
#include <cctype>
#include <limits>

namespace karaoke
{

namespace
{
const std::string kNote = "\xe2\x99\xab";  // ♫ U+266B

std::string trim (const std::string& s)
{
    const auto isSpace = [] (unsigned char c) { return std::isspace (c) != 0; };
    auto b = std::find_if_not (s.begin(), s.end(), isSpace);
    auto e = std::find_if_not (s.rbegin(), s.rend(), isSpace).base();
    return b < e ? std::string (b, e) : std::string();
}

bool startsWith (const std::string& s, const std::string& p) { return s.size() >= p.size() && s.compare (0, p.size(), p) == 0; }
bool endsWith (const std::string& s, const std::string& p) { return s.size() >= p.size() && s.compare (s.size() - p.size(), p.size(), p) == 0; }

void shiftLine (LyricLine& l, double delta)
{
    l.time = std::max (0.0, l.time + delta);
    for (auto& w : l.words) w.time = std::max (0.0, w.time + delta);
}

double lastTime (const LyricLine& l)
{
    return l.words.empty() ? l.time : std::max (l.time, l.words.back().time);
}

void sortLines (Lyrics& l)
{
    std::stable_sort (l.lines.begin(), l.lines.end(),
                      [] (const LyricLine& a, const LyricLine& b) { return a.time < b.time; });
}
} // namespace

bool isHeaderText (const std::string& text)
{
    const auto t = trim (text);
    return t.size() > 2 * kNote.size() && startsWith (t, kNote) && endsWith (t, kNote);
}

std::string headerTitle (const std::string& text)
{
    if (! isHeaderText (text)) return {};
    const auto t = trim (text);
    return trim (t.substr (kNote.size(), t.size() - 2 * kNote.size()));
}

std::string makeHeaderText (const std::string& title)
{
    return kNote + " " + trim (title) + " " + kNote;
}

std::vector<Section> findSections (const Lyrics& lyrics)
{
    std::vector<Section> out;
    const auto& lines = lyrics.lines;

    for (int i = 0; i < (int) lines.size(); ++i)
    {
        if (isHeaderText (lines[(size_t) i].text))
        {
            Section s;
            s.first = i;
            s.start = lines[(size_t) i].time;
            s.title = headerTitle (lines[(size_t) i].text);
            s.hasHeader = true;
            out.push_back (s);
        }
    }

    if (! lines.empty() && (out.empty() || out.front().first > 0))
    {
        Section s;
        s.first = 0;
        s.start = lines.front().time;
        out.insert (out.begin(), s);
    }

    for (size_t k = 0; k < out.size(); ++k)
        out[k].end = k + 1 < out.size() ? out[k + 1].first : (int) lines.size();

    return out;
}

int sectionIndexAt (const std::vector<Section>& sections, double t)
{
    int idx = -1;
    for (int i = 0; i < (int) sections.size(); ++i)
        if (sections[(size_t) i].start <= t) idx = i;
    return idx;
}

double sectionEndTime (const Lyrics& lyrics, const Section& section)
{
    double end = section.start;
    for (int i = section.first; i < section.end && i < (int) lyrics.lines.size(); ++i)
        end = std::max (end, lastTime (lyrics.lines[(size_t) i]));
    return end;
}

Lyrics shiftAll (const Lyrics& lyrics, double delta)
{
    Lyrics out = lyrics;
    for (auto& l : out.lines) shiftLine (l, delta);
    return out;
}

Lyrics shiftSection (const Lyrics& lyrics, int sectionIndex, double delta, bool ripple)
{
    const auto secs = findSections (lyrics);
    if (sectionIndex < 0 || sectionIndex >= (int) secs.size())
        return lyrics;

    Lyrics out = lyrics;
    const auto& s = secs[(size_t) sectionIndex];
    const int last = ripple ? (int) out.lines.size() : s.end;
    for (int i = s.first; i < last; ++i)
        shiftLine (out.lines[(size_t) i], delta);
    sortLines (out);
    return out;
}

InsertResult insertSong (const Lyrics& base, const Lyrics& song, double at, const std::string& title,
                         int replaceSection, double pushLater)
{
    InsertResult res;
    Lyrics out = base;

    if (replaceSection >= 0)
    {
        const auto secs = findSections (out);
        if (replaceSection < (int) secs.size())
        {
            const auto& s = secs[(size_t) replaceSection];
            at = s.start;
            out.lines.erase (out.lines.begin() + s.first, out.lines.begin() + s.end);
        }
    }

    std::vector<LyricLine> add;
    const bool songHasOwnHeader = ! song.lines.empty() && isHeaderText (song.lines.front().text);
    if (! songHasOwnHeader)
        add.push_back ({ at, makeHeaderText (title.empty() ? std::string ("Song") : title), {} });

    const double delta = at - song.offsetSeconds;
    for (auto l : song.lines)
    {
        shiftLine (l, delta);
        add.push_back (std::move (l));
    }

    double newEnd = at;
    for (const auto& l : add) newEnd = std::max (newEnd, lastTime (l));

    // Next existing section that starts after the insertion point.
    double nextStart = std::numeric_limits<double>::max();
    for (const auto& s : findSections (out))
        if (s.start > at) { nextStart = s.start; break; }

    if (nextStart != std::numeric_limits<double>::max())
        res.overlap = std::max (0.0, newEnd + 1.0 - nextStart);

    if (pushLater > 0.0)
        for (auto& l : out.lines)
            if (l.time > at) shiftLine (l, pushLater);

    out.lines.insert (out.lines.end(), add.begin(), add.end());
    sortLines (out);
    res.lyrics = std::move (out);
    return res;
}

Lyrics replaceSectionLines (const Lyrics& lyrics, int sectionIndex, const std::vector<LyricLine>& lines)
{
    const auto secs = findSections (lyrics);
    if (sectionIndex < 0 || sectionIndex >= (int) secs.size())
        return lyrics;

    Lyrics out = lyrics;
    const auto& s = secs[(size_t) sectionIndex];
    const int keep = s.hasHeader ? s.first + 1 : s.first;
    out.lines.erase (out.lines.begin() + keep, out.lines.begin() + s.end);
    out.lines.insert (out.lines.end(), lines.begin(), lines.end());
    sortLines (out);
    return out;
}

Lyrics renameSection (const Lyrics& lyrics, int sectionIndex, const std::string& title)
{
    const auto secs = findSections (lyrics);
    const auto t = trim (title);
    if (t.empty() || sectionIndex < 0 || sectionIndex >= (int) secs.size())
        return lyrics;

    Lyrics out = lyrics;
    const auto& s = secs[(size_t) sectionIndex];
    if (s.hasHeader)
    {
        out.lines[(size_t) s.first].text = makeHeaderText (t);
    }
    else
    {
        out.lines.insert (out.lines.begin() + s.first, LyricLine { s.start, makeHeaderText (t), {} });
    }
    return out;
}

} // namespace karaoke
