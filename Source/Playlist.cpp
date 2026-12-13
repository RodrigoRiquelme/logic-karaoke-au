#include "Playlist.h"

#include <algorithm>
#include <cctype>
#include <cmath>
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

std::vector<int> sectionTapTargets (const Lyrics& lyrics, int sectionIndex)
{
    std::vector<int> out;
    const auto secs = findSections (lyrics);
    if (sectionIndex < 0 || sectionIndex >= (int) secs.size())
        return out;
    const auto& s = secs[(size_t) sectionIndex];
    for (int i = s.first; i < s.end; ++i)
    {
        const auto& t = lyrics.lines[(size_t) i].text;
        if (! isHeaderText (t) && ! trim (t).empty())
            out.push_back (i);
    }
    return out;
}

Lyrics applySectionTaps (const Lyrics& lyrics, int sectionIndex, const std::vector<double>& tapTimes)
{
    return applySectionTapsFrom (lyrics, sectionIndex, 0, tapTimes);
}

Lyrics applySectionTapsFrom (const Lyrics& lyrics, int sectionIndex, int firstTarget, const std::vector<double>& tapTimesIn)
{
    const auto secs = findSections (lyrics);
    const auto targets = sectionTapTargets (lyrics, sectionIndex);
    if (targets.empty() || tapTimesIn.empty() || firstTarget < 0 || firstTarget >= (int) targets.size())
        return lyrics;

    const auto first = (size_t) firstTarget;
    const auto timeOf = [&] (size_t k) { return lyrics.lines[(size_t) targets[k]].time; };

    // Taps never go before the kept line in front of them (keeps line order intact).
    auto tapTimes = tapTimesIn;
    const double floorTime = first > 0 ? timeOf (first - 1) + 0.05 : 0.0;
    for (auto& t : tapTimes) t = std::max (t, floorTime);

    Lyrics out = lyrics;
    const auto& s = secs[(size_t) sectionIndex];
    const size_t tapped = std::min (tapTimes.size(), targets.size() - first);
    const size_t afterTapped = first + tapped;
    const double lastTap = tapTimes[tapped - 1];

    // Untapped lines carry the correction of the last tapped line (so drift fixed by the taps stays fixed),
    // and are never placed before the last tap.
    double remainDelta = 0.0;
    if (afterTapped < targets.size())
    {
        const double carry = lastTap - timeOf (afterTapped - 1);
        remainDelta = std::max (carry, lastTap + 0.05 - timeOf (afterTapped));
    }

    // Pass 1: delta for every tap target (0 before the starting line).
    std::vector<double> targetDelta (targets.size(), 0.0);
    for (size_t k = first; k < targets.size(); ++k)
        targetDelta[k] = k < afterTapped ? tapTimes[k - first] - timeOf (k) : remainDelta;

    // Pass 2: shift lines. Blank lines follow the target before them but never pass the next target.
    size_t k = 0;
    double delta = targetDelta[0];  // blank lines before the first target
    for (int i = s.first; i < s.end; ++i)
    {
        auto& line = out.lines[(size_t) i];
        if (isHeaderText (line.text))
            continue;
        if (k < targets.size() && targets[k] == i)
        {
            delta = targetDelta[k++];
            shiftLine (line, delta);
            continue;
        }
        shiftLine (line, delta);
        if (k < targets.size())
            line.time = std::min (line.time, timeOf (k) + targetDelta[k]);
    }
    sortLines (out);
    return out;
}

int tapTargetAt (const Lyrics& lyrics, int sectionIndex, double t)
{
    const auto targets = sectionTapTargets (lyrics, sectionIndex);
    int idx = 0;
    for (int k = 0; k < (int) targets.size(); ++k)
        if (lyrics.lines[(size_t) targets[(size_t) k]].time <= t) idx = k;
    return idx;
}

int nearestTapTarget (const Lyrics& lyrics, int sectionIndex, double t)
{
    const auto targets = sectionTapTargets (lyrics, sectionIndex);
    int best = 0;
    double bestDist = std::numeric_limits<double>::max();
    for (int k = 0; k < (int) targets.size(); ++k)
    {
        const double d = std::abs (lyrics.lines[(size_t) targets[(size_t) k]].time - t);
        if (d <= bestDist) { bestDist = d; best = k; }
    }
    return best;
}

int tapStartAfterCurrent (const Lyrics& lyrics, int sectionIndex, double t)
{
    const auto targets = sectionTapTargets (lyrics, sectionIndex);
    if (targets.empty()) return -1;
    const int k = tapTargetAt (lyrics, sectionIndex, t);
    if (lyrics.lines[(size_t) targets[(size_t) k]].time > t) return 0;  // nothing showing yet
    return k + 1 < (int) targets.size() ? k + 1 : -1;
}

double sectionOverlap (const Lyrics& lyrics, int sectionIndex)
{
    const auto secs = findSections (lyrics);
    if (sectionIndex < 0 || sectionIndex + 1 >= (int) secs.size())
        return 0.0;
    return std::max (0.0, sectionEndTime (lyrics, secs[(size_t) sectionIndex]) + 1.0 - secs[(size_t) sectionIndex + 1].start);
}

} // namespace karaoke
