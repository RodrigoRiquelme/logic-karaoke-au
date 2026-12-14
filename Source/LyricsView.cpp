#include "LyricsView.h"
#include "Playlist.h"

#include <cmath>

namespace
{
const juce::Colour kBgTop   { 0xff15122a };
const juce::Colour kBgBot   { 0xff05040c };
const juce::Colour kIdle    { 0xffe8e6f0 };
const juce::Colour kSung    { 0xffffc93c };
const juce::Colour kTapNext { 0xff4fd1c5 };

juce::Font makeFont (float h) { return juce::Font (juce::FontOptions (h, juce::Font::bold)); }

float textWidth (const juce::Font& f, const juce::String& s)
{
    return juce::GlyphArrangement::getStringWidth (f, s);
}
} // namespace

bool LyricsView::update (double hostSeconds, bool playing)
{
    karaoke::Position p;
    if (model_ != nullptr)
        p = model_->positionAt (hostSeconds);

    // Pressing play in Logic returns to following the playhead.
    if (playing && ! wasPlaying_)
        browsing_ = false;
    wasPlaying_ = playing;

    const float target = browsing_ ? browseTarget_ : (float) juce::jmax (0, p.lineIndex);
    const float newScroll = std::abs (target - scroll_) < 0.002f ? target : scroll_ + (target - scroll_) * 0.22f;

    const bool changed = p.lineIndex != pos_.lineIndex || p.wordIndex != pos_.wordIndex
                         || std::abs (p.lineProgress - pos_.lineProgress) > 1e-4
                         || std::abs (p.wordProgress - pos_.wordProgress) > 1e-4
                         || std::abs (newScroll - scroll_) > 1e-6f || (recorder_ != nullptr && recorder_->isActive());
    pos_ = p;
    scroll_ = newScroll;
    if (changed) repaint();
    return changed;
}

void LyricsView::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (kBgTop, 0, 0, kBgBot, 0, (float) getHeight(), false));
    g.fillAll();

    if (recorder_ != nullptr && recorder_->isActive())
        paintTapSync (g);
    else
        paintLyrics (g);
}

float LyricsView::fillFraction (const karaoke::LyricLine& line, const juce::Font& font) const
{
    if (line.words.empty() || pos_.wordIndex < 0)
        return line.words.empty() ? (float) pos_.lineProgress : 0.0f;

    float total = 0.0f, done = 0.0f;
    for (int i = 0; i < (int) line.words.size(); ++i)
    {
        const float w = textWidth (font, juce::String::fromUTF8 (line.words[(size_t) i].text.c_str()));
        if (i < pos_.wordIndex) done += w;
        else if (i == pos_.wordIndex) done += w * (float) pos_.wordProgress;
        total += w;
    }
    return total > 0.0f ? done / total : 0.0f;
}

void LyricsView::drawLine (juce::Graphics& g, const juce::String& text, float y, float baseHeight,
                           float alpha, bool current, float fill, juce::Colour idle)
{
    if (alpha <= 0.01f || text.isEmpty()) return;

    const float margin = 24.0f;
    const float avail = (float) getWidth() - 2.0f * margin;
    auto font = makeFont (baseHeight);
    const float w = textWidth (font, text);
    if (w > avail && w > 0.0f)
    {
        font = makeFont (baseHeight * avail / w);
    }
    const float tw = juce::jmin (w, avail);
    const float x = ((float) getWidth() - tw) * 0.5f;
    const auto area = juce::Rectangle<float> (x, y - font.getHeight() * 0.5f, tw + 2.0f, font.getHeight());

    g.setFont (font);
    g.setColour (idle.withAlpha (alpha));
    g.drawText (text, area, juce::Justification::centredLeft, false);

    if (current && fill > 0.0f)
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (area.withWidth (area.getWidth() * fill).toNearestInt());
        g.setColour (kSung);
        g.drawText (text, area, juce::Justification::centredLeft, false);
    }
}

void LyricsView::paintLyrics (juce::Graphics& g)
{
    const float h = (float) getHeight();
    const float base = juce::jlimit (16.0f, 120.0f, h * 0.11f) * fontScale_;

    if (model_ == nullptr || model_->lyrics().empty())
    {
        g.setColour (kIdle.withAlpha (0.6f));
        g.setFont (makeFont (18.0f));
        g.drawText (hasDraft_ ? "Draft lyrics ready - press Tap Sync to time them, or Edit to keep writing"
                              : "Load an .lrc file, paste lyrics, or click Edit to write",
                    getLocalBounds(), juce::Justification::centred);
        return;
    }

    const auto& lines = model_->lyrics().lines;
    const float centreY = h * 0.45f;
    const float spacing = base * 1.6f;

    const int first = juce::jmax (0, (int) std::floor (scroll_) - 3);
    const int last  = juce::jmin ((int) lines.size() - 1, (int) std::ceil (scroll_) + 4);

    for (int i = first; i <= last; ++i)
    {
        const float rel = (float) i - scroll_;
        const float y = centreY + rel * spacing;
        const bool current = i == pos_.lineIndex;
        const float dist = std::abs (rel);
        const float alpha = current ? 1.0f : juce::jlimit (0.0f, 0.55f, 0.55f - (dist - 1.0f) * 0.2f);
        const float size = current ? base : base * 0.72f;
        const auto& line = lines[(size_t) i];
        const auto text = juce::String::fromUTF8 (line.text.c_str());
        if (karaoke::isHeaderText (line.text))
        {
            // Song header (playlist): yellow title card, no karaoke fill.
            drawLine (g, text, y, size * 0.7f, current ? 1.0f : alpha * 1.3f, false, 0.0f, kSung);
            continue;
        }
        drawLine (g, text, y, size, alpha, current, current ? fillFraction (line, makeFont (size)) : 0.0f, kIdle);
    }

    const bool onHeader = pos_.lineIndex >= 0 && karaoke::isHeaderText (lines[(size_t) pos_.lineIndex].text);
    titleArea_ = {};
    if (playlist_ && pos_.lineIndex >= 0)
    {
        // Current song name, top-left.
        juce::String title;
        for (int i = pos_.lineIndex; i >= 0; --i)
            if (karaoke::isHeaderText (lines[(size_t) i].text))
            {
                title = juce::String::fromUTF8 (karaoke::headerTitle (lines[(size_t) i].text).c_str());
                break;
            }
        if (title.isEmpty()) title = "Untitled";
        {
            const auto label = juce::String (juce::CharPointer_UTF8 ("\xe2\x99\xab ")) + title
                               + juce::String (juce::CharPointer_UTF8 ("  \xe2\x9c\x8e"));  // pencil = editable
            const auto font = makeFont (13.0f);
            titleArea_ = getLocalBounds().reduced (12, 6).removeFromTop (18)
                             .withWidth ((int) textWidth (font, label) + 8);
            g.setColour (kSung.withAlpha (0.7f));
            g.setFont (font);
            g.drawText (label, titleArea_, juce::Justification::centredLeft);
        }
    }

    if (! browsing_ && (pos_.lineIndex < 0 || onHeader))
    {
        g.setColour (kSung.withAlpha (0.8f));
        g.setFont (makeFont (base * 0.5f));
        g.drawText (juce::CharPointer_UTF8 ("\xe2\x99\xaa"), getLocalBounds().withHeight ((int) (centreY - spacing)),
                    juce::Justification::centred);
    }

    followArea_ = {};
    if (browsing_)
    {
        // Browse mode pill: Logic's playhead is untouched; click (or press play) to follow again.
        const auto font = makeFont (14.0f);
        const auto label = juce::String (juce::CharPointer_UTF8 ("\xe2\x86\xa9  Follow playhead"));
        const int w = (int) textWidth (font, label) + 28;
        followArea_ = juce::Rectangle<int> (w, 30).withCentre ({ getWidth() / 2, getHeight() - 26 });
        g.setColour (juce::Colour (0xff4fd1c5).withAlpha (0.9f));
        g.fillRoundedRectangle (followArea_.toFloat(), 15.0f);
        g.setColour (juce::Colour (0xff05040c));
        g.setFont (font);
        g.drawText (label, followArea_, juce::Justification::centred);

        g.setColour (kIdle.withAlpha (0.45f));
        g.setFont (makeFont (12.0f));
        g.drawText ("Browsing - Logic is not moved", getLocalBounds().reduced (12, 6).removeFromTop (18),
                    juce::Justification::centredRight);
    }
}

void LyricsView::mouseUp (const juce::MouseEvent& e)
{
    if (browsing_ && followArea_.contains (e.getPosition()))
    {
        followPlayhead();
        return;
    }
    if (playlist_ && titleArea_.contains (e.getPosition()) && onTitleClicked)
        onTitleClicked();
}

void LyricsView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    if (model_ == nullptr || model_->lyrics().empty() || (recorder_ != nullptr && recorder_->isActive()))
        return;

    if (! browsing_)
    {
        browsing_ = true;
        browseTarget_ = scroll_;
    }
    const float lines = (float) model_->lyrics().lines.size();
    const float step = w.isSmooth ? 6.0f : 10.0f;  // trackpad vs. wheel notches
    browseTarget_ = juce::jlimit (0.0f, juce::jmax (0.0f, lines - 1.0f), browseTarget_ - w.deltaY * step);
    repaint();
}

void LyricsView::paintTapSync (juce::Graphics& g)
{
    const float h = (float) getHeight();
    const float base = juce::jlimit (16.0f, 90.0f, h * 0.09f) * fontScale_;
    const auto& lines = recorder_->lines();
    const int next = recorder_->nextIndex();
    const float spacing = base * 1.5f;

    g.setColour (kTapNext);
    g.setFont (makeFont (14.0f));
    g.drawText (tapPickHint_
                    ? juce::String (juce::CharPointer_UTF8 ("TAP FROM HERE - tap when the boxed line starts (choose another start line with \xe2\x96\xb2 \xe2\x96\xbc)"))
                    : "TAP SYNC - tap when the boxed line starts. "
                        + juce::String (next) + "/" + juce::String ((int) lines.size()),
                getLocalBounds().removeFromTop (28), juce::Justification::centred);

    // One focus line: the centre is the line you are setting (boxed, TAP). Tap when you hear it start;
    // it then moves up (done) and the next line slides into the centre. No competing yellow line.
    const float centreY = h * 0.48f;
    const float boxH = base * 1.5f;

    // Context above the first tap: the kept line (Tap from here), dimmed and marked as unchanged.
    if (next == 0 && tapAnchor_.isNotEmpty())
    {
        drawLine (g, tapAnchor_, centreY - spacing, base * 0.72f, 0.45f, false, 0.0f, kIdle);
        g.setColour (kIdle.withAlpha (0.4f));
        g.setFont (makeFont (11.0f));
        g.drawText ("kept", juce::Rectangle<float> (16.0f, centreY - spacing - 10.0f, 60.0f, 20.0f),
                    juce::Justification::centredLeft);
    }

    for (int i = juce::jmax (0, next - 2); i <= juce::jmin ((int) lines.size() - 1, next + 3); ++i)
    {
        const float y = centreY + (float) (i - next) * spacing;
        const auto text = juce::String::fromUTF8 (lines[(size_t) i].c_str());

        if (i == next)
        {
            const auto box = juce::Rectangle<float> (12.0f, y - boxH * 0.5f, (float) getWidth() - 24.0f, boxH);
            g.setColour (kTapNext.withAlpha (0.16f));
            g.fillRoundedRectangle (box, 10.0f);
            g.setColour (kTapNext);
            g.drawRoundedRectangle (box, 10.0f, 2.0f);
            g.setFont (makeFont (13.0f));
            g.drawText (juce::CharPointer_UTF8 ("TAP \xe2\x96\xb8"), box.withWidth (64.0f).translated (12.0f, 0.0f),
                        juce::Justification::centredLeft);
            drawLine (g, text, y, base, 1.0f, false, 0.0f, kIdle);
        }
        else if (i < next)
        {
            drawLine (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x9c\x93 ")) + text, y, base * 0.72f, 0.4f, false, 0.0f, kSung);
        }
        else
        {
            drawLine (g, text, y, base * 0.72f, 0.5f, false, 0.0f, kIdle);
        }
    }

    if (recorder_->isComplete())
    {
        g.setColour (kSung);
        g.setFont (makeFont (base * 0.6f));
        g.drawText ("Done! Press Finish to apply.", getLocalBounds().removeFromBottom ((int) (h * 0.25f)),
                    juce::Justification::centred);
    }
}
