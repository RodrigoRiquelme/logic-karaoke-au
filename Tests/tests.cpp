// Minimal dependency-free test runner for the karaoke core.
#include "LrcParser.h"
#include "LyricsModel.h"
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

int main()
{
    testJson();
    testTimestamps();
    testParse();
    testWords();
    testModel();
    testTapSync();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
