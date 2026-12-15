// Minimal dependency-free test runner for the karaoke core.
#include "LrcParser.h"
#include "LyricsModel.h"
#include "Playlist.h"
#include "QrCode.h"
#include "RemoteJson.h"
#include "TapSyncRecorder.h"

#include <cmath>
#include <cstdio>

using namespace karaoke;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        ++checks;                                                                \
        if (! (cond)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

static bool near (double a, double b, double eps = 1e-6) { return std::fabs (a - b) < eps; }

static void testTimestamps()
{
    double t = 0;
    CHECK (parseTimestamp ("01:02.50", t) && near (t, 62.5));
    CHECK (parseTimestamp ("00:05", t) && near (t, 5.0));
    CHECK (parseTimestamp ("00:05.123", t) && near (t, 5.123));
    CHECK (parseTimestamp ("00:05:25", t) && near (t, 5.25));
    CHECK (parseTimestamp ("12:00.0", t) && near (t, 720.0));
    CHECK (! parseTimestamp ("ar:Someone", t));
    CHECK (! parseTimestamp ("00:", t));
    CHECK (! parseTimestamp (":10", t));
    CHECK (! parseTimestamp ("00:10.", t));
    CHECK (! parseTimestamp ("00:10.5x", t));

    CHECK (formatTimestamp (62.5) == "01:02.50");
    CHECK (formatTimestamp (-3) == "00:00.00");
    CHECK (formatTimestamp (59.999) == "01:00.00");
}

static void testParse()
{
    const auto l = parseLrc ("[ti:Song]\r\n[ar:Band]\n[offset:+250]\n"
                             "[00:10.00]Second\n"
                             "[00:05.00][00:20.00]Chorus  \n"
                             "garbage line\n"
                             "[bad]nothing\n"
                             "[00:30.00]\n");
    CHECK (l.title == "Song");
    CHECK (l.artist == "Band");
    CHECK (near (l.offsetSeconds, 0.25));
    CHECK (l.lines.size() == 4);
    CHECK (near (l.lines[0].time, 5.0) && l.lines[0].text == "Chorus");
    CHECK (near (l.lines[1].time, 10.0) && l.lines[1].text == "Second");
    CHECK (near (l.lines[2].time, 20.0) && l.lines[2].text == "Chorus");
    CHECK (near (l.lines[3].time, 30.0) && l.lines[3].text.empty());

    CHECK (near (parseLrc ("[offset:-1500]\n[00:01]a").offsetSeconds, -1.5));
    CHECK (parseLrc ("").empty());
    CHECK (! looksLikeLrc ("just\nplain lyrics"));
    CHECK (looksLikeLrc ("[00:01.00]hi"));
}

static void testWords()
{
    const auto l = parseLrc ("[00:10.00]<00:10.00>Hel<00:10.50>lo <00:11.00>world\n"
                             "[00:20.00]Lead <00:21.00>tail\n");
    CHECK (l.lines.size() == 2);
    const auto& a = l.lines[0];
    CHECK (a.text == "Hello world");
    CHECK (a.words.size() == 3);
    CHECK (near (a.words[1].time, 10.5) && a.words[1].text == "lo ");
    const auto& b = l.lines[1];
    CHECK (b.words.size() == 2);
    CHECK (near (b.words[0].time, 20.0) && b.words[0].text == "Lead ");

    // Round trip
    const auto again = parseLrc (toLrc (l));
    CHECK (again.lines.size() == 2);
    CHECK (again.lines[0].text == "Hello world");
    CHECK (again.lines[0].words.size() == 3);

    // Repeated timestamps shift word times
    const auto r = parseLrc ("[00:01.00][00:11.00]<00:01.00>a <00:02.00>b");
    CHECK (r.lines.size() == 2 && near (r.lines[1].words[1].time, 12.0));
}

static void testModel()
{
    LyricsModel m;
    CHECK (m.positionAt (5).lineIndex == -1);

    m.setLyrics (parseLrc ("[00:10.00]A\n[00:20.00]<00:20.00>B <00:22.00>C\n"));
    CHECK (m.positionAt (0).lineIndex == -1);
    auto p = m.positionAt (15);
    CHECK (p.lineIndex == 0 && near (p.lineProgress, 0.5) && p.wordIndex == -1);
    CHECK (m.positionAt (10).lineIndex == 0);

    p = m.positionAt (21);
    CHECK (p.lineIndex == 1 && p.wordIndex == 0 && near (p.wordProgress, 0.5));
    p = m.positionAt (23);
    CHECK (p.wordIndex == 1);
    CHECK (near (m.lineEnd (1), 22.0 + LyricsModel::kLastLineDuration));
    CHECK (m.positionAt (1000).lineIndex == 1 && near (m.positionAt (1000).lineProgress, 1.0));
    CHECK (near (m.lineEnd (99), 0.0));

    m.setUserOffset (1.0);
    CHECK (m.positionAt (9.5).lineIndex == 0);
    m.setUserOffset (0.0);

    m.setLyrics (parseLrc ("[offset:500]\n[00:10.00]A"));
    CHECK (m.positionAt (9.6).lineIndex == 0);
}

static void testTapSync()
{
    TapSyncRecorder r;
    r.start ("\n");
    CHECK (! r.isActive());

    r.start ("[00:01.00]One\n\n  Two \r\nThree");
    CHECK (r.isActive() && r.size() == 3 && r.lines()[0] == "One" && r.lines()[1] == "Two");
    CHECK (! r.tap (1.0));
    CHECK (! r.tap (0.5)); // clamped to 1.0
    r.undo();
    CHECK (r.nextIndex() == 1);
    CHECK (! r.tap (2.0));
    CHECK (r.tap (3.0));
    CHECK (r.isComplete());
    CHECK (r.tap (4.0)); // ignored
    const auto res = r.result();
    CHECK (res.lines.size() == 3 && near (res.lines[1].time, 2.0) && res.lines[2].text == "Three");
    r.cancel();
    CHECK (! r.isActive() && r.size() == 0);
    r.undo(); // no-op
}

static void testJson()
{
    CHECK (jsonEscape ("a\"b\\c\nd\te\x01") == "a\\\"b\\\\c\\nd\\te\\u0001");
    CHECK (jsonEscape ("canci\xc3\xb3n") == "canci\xc3\xb3n");
    CHECK (makeStateJson (12.3456, true, 7) == "{\"time\":12.346,\"playing\":true,\"version\":7}");
    CHECK (makeStateJson (-1.0 / 0.0, false, 0) == "{\"time\":0.000,\"playing\":false,\"version\":0}");

    const auto l = parseLrc ("[ti:T]\n[offset:500]\n[00:01.00]Hi \"x\"\n[00:02.00]<00:02.00>a <00:02.50>b");
    const auto j = makeLyricsJson (l, 0.25, 3);
    CHECK (j.find ("\"version\":3") != std::string::npos);
    CHECK (j.find ("\"offset\":0.750") != std::string::npos);
    CHECK (j.find ("\"title\":\"T\"") != std::string::npos);
    CHECK (j.find ("{\"t\":1.000,\"text\":\"Hi \\\"x\\\"\",\"words\":[]}") != std::string::npos);
    CHECK (j.find ("{\"t\":2.500,\"text\":\"b\"}") != std::string::npos);
    CHECK (makeLyricsJson (Lyrics {}, 0, 0) == "{\"version\":0,\"offset\":0.000,\"title\":\"\",\"artist\":\"\",\"lines\":[]}");
}

static void testPlaylist()
{
    const std::string N = "\xe2\x99\xab";
    CHECK (makeHeaderText (" Song B ") == N + " Song B " + N);
    CHECK (isHeaderText ("  " + N + " X " + N + " "));
    CHECK (! isHeaderText (N + N));
    CHECK (! isHeaderText ("\xe2\x99\xaa intro \xe2\x99\xaa"));  // single-note lines are normal lyrics
    CHECK (headerTitle (N + "  Song C " + N) == "Song C");
    CHECK (headerTitle ("plain").empty());

    // Empty base: insert creates header + shifted lines; song's own [offset:] is baked
    const auto song = parseLrc ("[ti:One]\n[offset:500]\n[00:01.00]a\n[00:02.00]<00:02.00>b <00:02.50>c");
    auto r = insertSong (Lyrics {}, song, 10.0, "One");
    CHECK (r.overlap == 0.0);
    CHECK (r.lyrics.lines.size() == 3);
    CHECK (isHeaderText (r.lyrics.lines[0].text) && near (r.lyrics.lines[0].time, 10.0));
    CHECK (near (r.lyrics.lines[1].time, 10.5));
    CHECK (near (r.lyrics.lines[2].words[1].time, 12.0));

    // Untitled leading section + headed sections
    auto base = parseLrc ("[00:00.00]intro\n[00:05.00]x");
    auto two = insertSong (base, parseLrc ("[00:00.00]p\n[00:03.00]q"), 20.0, "Two").lyrics;
    auto secs = findSections (two);
    CHECK (secs.size() == 2);
    CHECK (! secs[0].hasHeader && secs[0].first == 0 && secs[0].end == 2);
    CHECK (secs[1].hasHeader && secs[1].title == "Two" && near (secs[1].start, 20.0) && secs[1].end == 5);
    CHECK (sectionIndexAt (secs, -1.0) == -1);
    CHECK (sectionIndexAt (secs, 19.9) == 0);
    CHECK (sectionIndexAt (secs, 20.0) == 1);
    CHECK (near (sectionEndTime (two, secs[1]), 23.0));
    CHECK (findSections (Lyrics {}).empty());
    CHECK (sectionIndexAt ({}, 5.0) == -1);

    // Overlap detection + push later
    auto three = insertSong (two, parseLrc ("[00:00.00]m\n[00:12.00]n"), 10.0, "Mid");
    CHECK (near (three.overlap, 3.0));  // ends 22 + 1s gap - next start 20
    auto pushed = insertSong (two, parseLrc ("[00:00.00]m\n[00:12.00]n"), 10.0, "Mid", -1, three.overlap);
    auto ps = findSections (pushed.lyrics);
    CHECK (ps.size() == 3 && ps[1].title == "Mid" && near (ps[2].start, 23.0));

    // Shift a section with and without ripple
    auto noRipple = shiftSection (pushed.lyrics, 1, 1.0, false);
    auto nr = findSections (noRipple);
    CHECK (near (nr[1].start, 11.0) && near (nr[2].start, 23.0));
    auto ripple = shiftSection (pushed.lyrics, 1, -1.0, true);
    auto rr = findSections (ripple);
    CHECK (near (rr[1].start, 9.0) && near (rr[2].start, 22.0) && near (rr[0].start, 0.0));
    CHECK (shiftSection (pushed.lyrics, 9, 1.0, true).lines.size() == pushed.lyrics.lines.size());
    CHECK (near (shiftAll (base, -2.0).lines[0].time, 0.0));  // clamped at 0
    CHECK (near (shiftAll (base, -2.0).lines[1].time, 3.0));

    // Replace a section: keeps position, swaps content
    auto rep = insertSong (pushed.lyrics, parseLrc ("[00:00.00]z"), 99.0, "New", 1);
    auto rs = findSections (rep.lyrics);
    CHECK (rs.size() == 3 && rs[1].title == "New" && near (rs[1].start, 10.0) && rs[1].end - rs[1].first == 2);

    // Song that already carries a header is not double-headed
    auto again = insertSong (Lyrics {}, parseLrc ("[00:00.00]" + N + " Own " + N + "\n[00:01.00]k"), 5.0, "Ignored");
    CHECK (again.lyrics.lines.size() == 2 && headerTitle (again.lyrics.lines[0].text) == "Own");

    // Replace section lines (tap sync) keeps header
    auto tapped = replaceSectionLines (two, 1, { { 21.0, "p2", {} }, { 22.0, "q2", {} } });
    auto ts = findSections (tapped);
    CHECK (ts[1].end - ts[1].first == 3 && tapped.lines[ts[1].first + 1].text == "p2");
    auto tapped0 = replaceSectionLines (two, 0, { { 1.0, "only", {} } });
    CHECK (tapped0.lines[0].text == "only" && findSections (tapped0).size() == 2);
    CHECK (replaceSectionLines (two, 7, {}).lines.size() == two.lines.size());

    // Round trip through LRC keeps sections
    CHECK (findSections (parseLrc (toLrc (pushed.lyrics))).size() == 3);

    // Rename: existing header, untitled leading section, invalid input
    auto rn = renameSection (pushed.lyrics, 1, "  Real Name ");
    CHECK (findSections (rn)[1].title == "Real Name" && rn.lines.size() == pushed.lyrics.lines.size());
    auto rn0 = renameSection (pushed.lyrics, 0, "Opener");
    auto r0s = findSections (rn0);
    CHECK (r0s.size() == 3 && r0s[0].hasHeader && r0s[0].title == "Opener" && near (r0s[0].start, 0.0));
    CHECK (rn0.lines.size() == pushed.lyrics.lines.size() + 1);
    CHECK (renameSection (pushed.lyrics, 1, "  ").lines[ps[1].first].text == pushed.lyrics.lines[ps[1].first].text);
    CHECK (renameSection (pushed.lyrics, 8, "x").lines.size() == pushed.lyrics.lines.size());

    // Tap sync on one section
    const auto pl = parseLrc ("[00:00.00]" + N + " A " + N + "\n[00:01.00]a1\n[00:02.00]\n[00:03.00]<00:03.00>a2 <00:03.50>w\n[00:05.00]a3\n"
                              "[00:20.00]" + N + " B " + N + "\n[00:21.00]b1");
    const auto tg = sectionTapTargets (pl, 0);
    CHECK (tg.size() == 3 && tg[0] == 1 && tg[1] == 3 && tg[2] == 4);
    CHECK (sectionTapTargets (pl, 5).empty());

    // All lines tapped; blank line follows its previous line; words move with the line
    auto full = applySectionTaps (pl, 0, { 2.0, 6.0, 8.0 });
    auto fs = findSections (full);
    CHECK (full.lines.size() == pl.lines.size());
    CHECK (near (full.lines[0].time, 0.0) && headerTitle (full.lines[0].text) == "A");
    CHECK (near (full.lines[1].time, 2.0) && near (full.lines[2].time, 3.0));  // blank: +1 like a1
    CHECK (near (full.lines[3].time, 6.0) && near (full.lines[3].words[1].time, 6.5));
    CHECK (near (full.lines[4].time, 8.0));
    CHECK (near (fs[1].start, 20.0));  // other song untouched

    // Stopped early: untapped lines are kept and carry the last tap's correction (-0.5 s here)
    auto part = applySectionTaps (pl, 0, { 0.5 });
    CHECK (part.lines.size() == pl.lines.size());
    CHECK (near (part.lines[1].time, 0.5) && near (part.lines[3].time, 2.5) && near (part.lines[4].time, 4.5));

    // Stopped early after a late tap: the rest moves by the same +3 s, spacing kept
    auto late = applySectionTaps (pl, 0, { 4.0 });
    CHECK (near (late.lines[3].time, 6.0) && near (late.lines[4].time, 8.0));
    CHECK (late.lines[3].text == "a2 w" && late.lines[4].text == "a3");

    // Invalid input leaves lyrics unchanged
    CHECK (applySectionTaps (pl, 0, {}).lines[1].time == pl.lines[1].time);
    CHECK (applySectionTaps (pl, 9, { 1.0 }).lines.size() == pl.lines.size());

    // Overlap with the next song
    CHECK (sectionOverlap (pl, 0) == 0.0);

    // Retime from a given line: earlier lines untouched
    CHECK (tapTargetAt (pl, 0, 0.5) == 0);
    CHECK (tapTargetAt (pl, 0, 3.2) == 1);
    CHECK (tapTargetAt (pl, 0, 99.0) == 2);
    // Nearest line start: parking just before a line picks that line, not the previous one
    CHECK (nearestTapTarget (pl, 0, 2.8) == 1);  // a2 starts at 3.0, a1 at 1.0
    CHECK (nearestTapTarget (pl, 0, 1.4) == 0);
    CHECK (nearestTapTarget (pl, 0, 4.0) == 1 + 1);  // tie 3.0 / 5.0 -> later line
    CHECK (nearestTapTarget (pl, 0, -5.0) == 0);
    CHECK (nearestTapTarget (pl, 0, 99.0) == 2);
    // Tap from here starts after the line that is showing
    CHECK (tapStartAfterCurrent (pl, 0, 0.5) == 0);   // before a1: start at a1
    CHECK (tapStartAfterCurrent (pl, 0, 1.5) == 1);   // a1 showing: keep it, start at a2
    CHECK (tapStartAfterCurrent (pl, 0, 3.0) == 2);   // a2 showing
    CHECK (tapStartAfterCurrent (pl, 0, 9.0) == -1);  // last line showing: nothing after it
    CHECK (tapStartAfterCurrent (pl, 7, 1.0) == -1);
    auto from = applySectionTapsFrom (pl, 0, 1, { 3.4, 5.6 });
    CHECK (near (from.lines[1].time, 1.0) && near (from.lines[2].time, 2.0));  // a1 + blank kept
    CHECK (near (from.lines[3].time, 3.4) && near (from.lines[3].words[1].time, 3.9));
    CHECK (near (from.lines[4].time, 5.6));
    CHECK (near (findSections (from)[1].start, 20.0));
    // Stop after one tap: the rest carries the same +0.2 s correction
    auto from1 = applySectionTapsFrom (pl, 0, 1, { 3.2 });
    CHECK (near (from1.lines[3].time, 3.2) && near (from1.lines[4].time, 5.2));
    // A tap earlier than the kept line before it is clamped (order preserved); blank line never passes it
    auto early = applySectionTapsFrom (pl, 0, 1, { 0.2 });
    CHECK (near (early.lines[1].time, 1.0) && early.lines[1].text == "a1");
    CHECK (near (early.lines[2].time, 1.05) && early.lines[2].text.empty());
    CHECK (near (early.lines[3].time, 1.05) && early.lines[3].text == "a2 w");
    CHECK (applySectionTapsFrom (pl, 0, 3, { 1.0 }).lines[3].time == pl.lines[3].time);
    CHECK (applySectionTapsFrom (pl, 0, -1, { 1.0 }).lines[3].time == pl.lines[3].time);
    // Works for a plain single song (no headers = one section)
    const auto single = parseLrc ("[00:01.00]x\n[00:02.00]y\n[00:03.00]z");
    auto sr = applySectionTapsFrom (single, 0, 1, { 2.4, 3.6 });
    CHECK (near (sr.lines[0].time, 1.0) && near (sr.lines[1].time, 2.4) && near (sr.lines[2].time, 3.6));
    CHECK (near (sectionOverlap (applySectionTaps (pl, 0, { 2.0, 10.0, 19.5 }), 0), 0.5));
    CHECK (sectionOverlap (pl, 1) == 0.0);
    CHECK (sectionOverlap (pl, -1) == 0.0);
}

static void testEditorOps()
{
    size_t caret = 0;
    // Stamp a plain line
    auto s = stampLineAt ("Hello world\nSecond", 5, 12.5, caret);
    CHECK (s == "[00:12.50]Hello world\nSecond" && caret == 15);

    // Stamp replaces existing timestamp and keeps caret on text
    s = stampLineAt ("[00:01.00]Hello\n[00:05.00]Two", 28, 8.25, caret);
    CHECK (s == "[00:01.00]Hello\n[00:08.25]Two" && caret == 28);

    // Stamp when caret is inside the old timestamp places caret right after ']'
    s = stampLineAt ("[00:01.00]Hello", 3, 2.0, caret);
    CHECK (s == "[00:02.00]Hello" && caret == 10);

    // Insert into empty text
    s = insertTimedLineAt ("", 0, 3.5, caret);
    CHECK (s == "[00:03.50]" && caret == 10);

    // Insert on a non-empty line appends after that line (does not split mid-word)
    s = insertTimedLineAt ("[00:01.00]First\n[00:05.00]Third", 12, 3.0, caret);
    CHECK (s == "[00:01.00]First\n[00:03.00]\n[00:05.00]Third" && caret == 26);

    // Insert on a blank line reuses that blank line
    s = insertTimedLineAt ("[00:01.00]First\n   \n[00:05.00]Third", 17, 3.0, caret);
    CHECK (s == "[00:01.00]First\n[00:03.00]\n[00:05.00]Third" && caret == 26);

    // Find active line offset in raw LRC
    const std::string raw = "[ti:Song]\n[00:05.00]One\n[00:10.00]Two\n[00:20.00]Three";
    CHECK (findLineOffsetAtTime (raw, 0.0) == 0);
    CHECK (findLineOffsetAtTime (raw, 6.0) == raw.find ("[00:05.00]"));
    CHECK (findLineOffsetAtTime (raw, 10.0) == raw.find ("[00:10.00]"));
    CHECK (findLineOffsetAtTime (raw, 99.0) == raw.find ("[00:20.00]"));
}

static void testQr()
{
    CHECK (encodeQr ("").empty());
    CHECK (encodeQr (std::string (200, 'a')).empty());

    // Version 1 (<=17 bytes), Version 2 (<=32 bytes), Version 3 (<=53 bytes), Version 6 (2-block, >106 bytes)
    const auto q1 = encodeQr ("http://1.2.3.4:80");
    CHECK (q1.size == 21 && q1.modules.size() == 21 * 21);
    const auto q2 = encodeQr ("http://192.168.88.33:8765");
    CHECK (q2.size == 25 && q2.at (0, 0) && q2.at (3, 3) && ! q2.at (1, 1) && q2.at (8, 25 - 8));
    CHECK (encodeQr ("http://my-macbook-pro-studio.local:8765/index.html").size == 29);
    CHECK (encodeQr (std::string (120, 'x')).size == 41);
}

int main()
{
    testQr();
    testEditorOps();
    testPlaylist();
    testJson();
    testTimestamps();
    testParse();
    testWords();
    testModel();
    testTapSync();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
