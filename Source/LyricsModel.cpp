#include "LyricsModel.h"

#include <algorithm>

namespace karaoke
{

namespace
{
double clamp01 (double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
}

double LyricsModel::lineEnd (int index) const
{
    const auto& lines = lyrics_.lines;
    if (index < 0 || index >= (int) lines.size())
        return 0.0;

    if (index + 1 < (int) lines.size())
        return lines[(size_t) index + 1].time;

    const auto& l = lines[(size_t) index];
    const double base = l.words.empty() ? l.time : std::max (l.time, l.words.back().time);
    return base + kLastLineDuration;
}

Position LyricsModel::positionAt (double hostSeconds) const
{
    Position p;
    const auto& lines = lyrics_.lines;
    if (lines.empty())
        return p;

    const double q = hostSeconds + lyrics_.offsetSeconds + userOffset_;

    const auto it = std::upper_bound (lines.begin(), lines.end(), q,
                                      [] (double t, const LyricLine& l) { return t < l.time; });
    p.lineIndex = (int) (it - lines.begin()) - 1;
    if (p.lineIndex < 0)
        return p;

    const auto& line = lines[(size_t) p.lineIndex];
    const double end = lineEnd (p.lineIndex);
    p.lineProgress = end > line.time ? clamp01 ((q - line.time) / (end - line.time)) : 1.0;

    if (! line.words.empty())
    {
        const auto& w = line.words;
        const auto wit = std::upper_bound (w.begin(), w.end(), q,
                                           [] (double t, const LyricWord& x) { return t < x.time; });
        p.wordIndex = (int) (wit - w.begin()) - 1;
        if (p.wordIndex >= 0)
        {
            const double ws = w[(size_t) p.wordIndex].time;
            const double we = p.wordIndex + 1 < (int) w.size() ? w[(size_t) p.wordIndex + 1].time
                                                               : std::max (ws, end);
            p.wordProgress = we > ws ? clamp01 ((q - ws) / (we - ws)) : 1.0;
        }
    }
    return p;
}

} // namespace karaoke
