#pragma once

#include "LyricsModel.h"
#include "TapSyncRecorder.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Karaoke display: previous line dimmed, current line with colour sweep, upcoming lines preview. */
class LyricsView : public juce::Component
{
public:
    void setModel (const karaoke::LyricsModel* m) { model_ = m; }
    void setRecorder (const karaoke::TapSyncRecorder* r) { recorder_ = r; }
    void setFontScale (float s) { fontScale_ = s; }
    void setPlaylist (bool on) { playlist_ = on; repaint(); }
    /** Tap from here, before the first tap: show the "choose start line" hint. */
    void setTapPickHint (bool on) { tapPickHint_ = on; }
    /** Tap from here: the kept line shown in the centre before the first tap (empty = none). */
    void setTapAnchor (const juce::String& text) { tapAnchor_ = text; }
    void setHasDraft (bool on) { hasDraft_ = on; repaint(); }

    /** Called when the current song title (top-left, playlist mode) is clicked. */
    std::function<void()> onTitleClicked;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** Browse mode: the view was scrolled away from the playhead (Logic is never moved). */
    bool isBrowsing() const { return browsing_; }
    void followPlayhead() { browsing_ = false; repaint(); }

    /** Call at frame rate. Returns true if a repaint was triggered. */
    bool update (double hostSeconds, bool playing = false);

    void paint (juce::Graphics&) override;

private:
    void paintLyrics (juce::Graphics&);
    void paintTapSync (juce::Graphics&);
    void drawLine (juce::Graphics&, const juce::String& text, float y, float baseHeight,
                   float alpha, bool current, float fill, juce::Colour idle);
    float fillFraction (const karaoke::LyricLine&, const juce::Font&) const;

    const karaoke::LyricsModel* model_ = nullptr;
    const karaoke::TapSyncRecorder* recorder_ = nullptr;
    karaoke::Position pos_;
    float scroll_ = 0.0f;
    float fontScale_ = 1.0f;
    bool playlist_ = false;
    bool tapPickHint_ = false;
    juce::String tapAnchor_;
    bool hasDraft_ = false;
    juce::Rectangle<int> titleArea_;
    bool browsing_ = false;
    float browseTarget_ = 0.0f;
    bool wasPlaying_ = false;
    juce::Rectangle<int> followArea_;
};
