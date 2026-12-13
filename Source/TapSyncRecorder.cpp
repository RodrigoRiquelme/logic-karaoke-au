#include "TapSyncRecorder.h"

#include <algorithm>
#include <cctype>

namespace karaoke
{

namespace
{
std::string trim (const std::string& s)
{
    const auto isSpace = [] (unsigned char c) { return std::isspace (c) != 0; };
    auto b = std::find_if_not (s.begin(), s.end(), isSpace);
    auto e = std::find_if_not (s.rbegin(), s.rend(), isSpace).base();
    return b < e ? std::string (b, e) : std::string();
}

std::string stripLeadingTags (std::string s)
{
    s = trim (s);
    while (! s.empty() && s[0] == '[')
    {
        const auto close = s.find (']');
        if (close == std::string::npos) break;
        s = trim (s.substr (close + 1));
    }
    return s;
}
} // namespace

void TapSyncRecorder::start (const std::string& text)
{
    lines_.clear();
    times_.clear();
    next_ = 0;

    std::string cur;
    auto flush = [this, &cur]
    {
        const auto l = stripLeadingTags (cur);
        if (! l.empty()) lines_.push_back (l);
        cur.clear();
    };

    for (char c : text)
    {
        if (c == '\n') flush();
        else if (c != '\r') cur += c;
    }
    flush();

    active_ = ! lines_.empty();
}

void TapSyncRecorder::cancel()
{
    active_ = false;
    lines_.clear();
    times_.clear();
    next_ = 0;
}

bool TapSyncRecorder::tap (double seconds)
{
    if (! active_ || next_ >= (int) lines_.size())
        return isComplete();

    if (! times_.empty())
        seconds = std::max (seconds, times_.back());
    seconds = std::max (seconds, 0.0);

    times_.push_back (seconds);
    ++next_;
    return isComplete();
}

void TapSyncRecorder::undo()
{
    if (next_ > 0)
    {
        --next_;
        times_.pop_back();
    }
}

Lyrics TapSyncRecorder::result() const
{
    Lyrics l;
    for (size_t i = 0; i < times_.size(); ++i)
        l.lines.push_back ({ times_[i], lines_[i], {} });
    return l;
}

} // namespace karaoke
