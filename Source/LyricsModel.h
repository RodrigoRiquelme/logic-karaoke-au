#pragma once

#include "LrcParser.h"

namespace karaoke
{

struct Position
{
    int lineIndex = -1;        // -1 = before first line
    double lineProgress = 0.0; // 0..1 through current line
    int wordIndex = -1;        // -1 if no word timing
    double wordProgress = 0.0; // 0..1 through current word
};

/** Maps a host playhead time to the current lyric line/word. Not thread-safe: use from one thread. */
class LyricsModel
{
public:
    static constexpr double kLastLineDuration = 4.0;

    void setLyrics (Lyrics l) { lyrics_ = std::move (l); }
    const Lyrics& lyrics() const { return lyrics_; }

    /** Positive offset makes lyrics appear earlier. */
    void setUserOffset (double seconds) { userOffset_ = seconds; }
    double userOffset() const { return userOffset_; }

    Position positionAt (double hostSeconds) const;

    /** End time (absolute, lyric timeline) of the given line. */
    double lineEnd (int index) const;

private:
    Lyrics lyrics_;
    double userOffset_ = 0.0;
};

} // namespace karaoke
