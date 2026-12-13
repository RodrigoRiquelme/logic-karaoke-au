#pragma once

#include "LrcParser.h"

#include <string>
#include <vector>

namespace karaoke
{

// Song header lines look like "♫ Title ♫". They are ordinary LRC lines (other players show them as a
// title card); the plugin uses them as song/section boundaries in Playlist mode.
bool isHeaderText (const std::string& text);
std::string headerTitle (const std::string& text);
std::string makeHeaderText (const std::string& title);

struct Section
{
    int first = 0;          // index of first line (the header, if any)
    int end = 0;            // one past the last line
    double start = 0.0;     // time of first line
    std::string title;      // empty for untitled leading section
    bool hasHeader = false;
};

/** Splits lyrics into sections at header lines. Lines before the first header form an untitled section. */
std::vector<Section> findSections (const Lyrics& lyrics);

/** Index of the last section starting at or before t, or -1. */
int sectionIndexAt (const std::vector<Section>& sections, double t);

/** Time of the last line/word in the section. */
double sectionEndTime (const Lyrics& lyrics, const Section& section);

Lyrics shiftAll (const Lyrics& lyrics, double delta);

/** Shifts one section by delta seconds; with ripple, every following line moves too. */
Lyrics shiftSection (const Lyrics& lyrics, int sectionIndex, double delta, bool ripple);

struct InsertResult
{
    Lyrics lyrics;
    double overlap = 0.0;  // seconds the new song runs into the following one (0 if none)
};

/**
 * Inserts a song so that its time 0 lands at `at` (the song's own [offset:] is baked in), preceded by a header.
 * replaceSection >= 0 removes that section first and inserts at its start instead of `at`.
 * pushLater > 0 moves every existing line after the insertion point later by that amount.
 */
InsertResult insertSong (const Lyrics& base, const Lyrics& song, double at, const std::string& title,
                         int replaceSection = -1, double pushLater = 0.0);

/** Replaces a section's lyric lines (keeps its header) with the given absolute-time lines. */
Lyrics replaceSectionLines (const Lyrics& lyrics, int sectionIndex, const std::vector<LyricLine>& lines);

/** Sets a section's title (adds a header at its start if it had none). Empty title is ignored. */
Lyrics renameSection (const Lyrics& lyrics, int sectionIndex, const std::string& title);

/** Tap targets of a section: indices of its non-header, non-blank lines, in order. */
std::vector<int> sectionTapTargets (const Lyrics& lyrics, int sectionIndex);

/**
 * Applies tap times to a section's tap targets. Tapped lines move to their tap time (word timings move with
 * them). Untapped lines keep their spacing, pushed later only if needed to stay after the last tap.
 * Blank lines follow the line before them. The header and other sections are untouched.
 */
Lyrics applySectionTaps (const Lyrics& lyrics, int sectionIndex, const std::vector<double>& tapTimes);

/**
 * Same as applySectionTaps, but tapping starts at tap target `firstTarget`: earlier lines keep their times.
 * The first tap is clamped so it never lands before the previous (kept) line.
 */
Lyrics applySectionTapsFrom (const Lyrics& lyrics, int sectionIndex, int firstTarget, const std::vector<double>& tapTimes);

/** Index (into sectionTapTargets) of the target showing at time t: last one starting at or before t, else 0. */
int tapTargetAt (const Lyrics& lyrics, int sectionIndex, double t);

/** Index (into sectionTapTargets) of the target whose start is closest to t (ties pick the later line). */
int nearestTapTarget (const Lyrics& lyrics, int sectionIndex, double t);

/**
 * Where "Tap from here" starts: the line AFTER the one showing at time t (the showing line is kept as is).
 * Returns 0 if nothing is showing yet, and -1 if the showing line is the last one.
 */
int tapStartAfterCurrent (const Lyrics& lyrics, int sectionIndex, double t);

/** Seconds the section runs into the next one (end + 1 s gap - next start), or 0. */
double sectionOverlap (const Lyrics& lyrics, int sectionIndex);

} // namespace karaoke
