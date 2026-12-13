#pragma once

#include "LrcParser.h"

#include <string>
#include <vector>

namespace karaoke
{

/** Records line start times by tapping while the song plays. */
class TapSyncRecorder
{
public:
    /** Splits text into non-empty lines; existing [..] tags at line start are stripped. */
    void start (const std::string& text);
    void cancel();

    bool isActive() const { return active_; }
    bool isComplete() const { return active_ && next_ >= (int) lines_.size(); }

    /** Stamps the next line. Times never go backwards. Returns true when all lines are stamped. */
    bool tap (double seconds);
    void undo();

    int nextIndex() const { return next_; }
    int size() const { return (int) lines_.size(); }
    const std::vector<std::string>& lines() const { return lines_; }

    /** Lyrics built from the lines tapped so far. */
    Lyrics result() const;

private:
    std::vector<std::string> lines_;
    std::vector<double> times_;
    int next_ = 0;
    bool active_ = false;
};

} // namespace karaoke
