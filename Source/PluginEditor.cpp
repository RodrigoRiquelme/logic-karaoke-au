#include "PluginEditor.h"
#include "QrCode.h"

namespace
{
class QrPopup : public juce::Component
{
public:
    explicit QrPopup (const juce::String& url)
        : url_ (url), qr_ (karaoke::encodeQr (url.toStdString()))
    {
        setSize (240, 276);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff15122a));
        const int pad = 14;
        const int box = getWidth() - 2 * pad;
        const auto qrArea = juce::Rectangle<int> (pad, pad, box, box);

        g.setColour (juce::Colours::white);
        g.fillRoundedRectangle (qrArea.toFloat(), 8.0f);

        if (! qr_.empty())
        {
            const int quiet = 2;
            const int total = qr_.size + 2 * quiet;
            const int cell = juce::jmax (1, box / total);
            const int drawSize = cell * total;
            const int ox = qrArea.getX() + (box - drawSize) / 2;
            const int oy = qrArea.getY() + (box - drawSize) / 2;

            g.setColour (juce::Colours::black);
            for (int y = 0; y < qr_.size; ++y)
                for (int x = 0; x < qr_.size; ++x)
                    if (qr_.at (x, y))
                        g.fillRect (ox + (x + quiet) * cell, oy + (y + quiet) * cell, cell, cell);
        }

        auto footer = getLocalBounds().removeFromBottom (getHeight() - qrArea.getBottom()).reduced (8, 4);
        g.setColour (juce::Colour (0xff4fd1c5));
        g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
        g.drawText (url_, footer.removeFromTop (18), juce::Justification::centred, true);
        g.setColour (juce::Colour (0xffe8e6f0).withAlpha (0.65f));
        g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::plain)));
        g.drawText ("Scan with iPad / iPhone camera", footer, juce::Justification::centred, true);
    }

private:
    juce::String url_;
    karaoke::QrCode qr_;
};

bool isLyricsFile (const juce::String& path)
{
    const auto lower = path.toLowerCase();
    return lower.endsWith (".lrc") || lower.endsWith (".txt");
}
} // namespace

KaraokeEditor::KaraokeEditor (KaraokeProcessor& p)
    : AudioProcessorEditor (p), proc_ (p)
{
    view_.setModel (&proc_.model());
    view_.setRecorder (&recorder_);
    view_.setFontScale (proc_.getFontScale());
    addAndMakeVisible (view_);

    for (auto* b : { &loadBtn_, &pasteBtn_, &saveBtn_, &editBtn_, &tapSyncBtn_, &tapFromBtn_, &tapBtn_, &undoBtn_,
                     &editDoneBtn_, &editCancelBtn_, &insertLineBtn_, &stampLineBtn_, &editTapBtn_ })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    tapBtn_.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1f7a73));
    editDoneBtn_.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1f7a73));
    insertLineBtn_.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3260));

    lyricEditor_.setMultiLine (true, false);
    lyricEditor_.setReturnKeyStartsNewLine (true);
    lyricEditor_.setScrollbarsShown (true);
    lyricEditor_.setCaretVisible (true);
    lyricEditor_.setPopupMenuEnabled (true);
    lyricEditor_.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 15.0f, juce::Font::plain)));
    lyricEditor_.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0f0d1e));
    lyricEditor_.setColour (juce::TextEditor::textColourId, juce::Colour (0xffe8e6f0));
    lyricEditor_.setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff3a3260));
    lyricEditor_.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff2a2640));
    lyricEditor_.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xff4fd1c5));
    lyricEditor_.setTextToShowWhenEmpty (
        "Write lyrics here (plain text or [mm:ss.xx] lines).\n"
        "Use '+ Line' (Cmd+Return) to add a line at Logic's playhead, or 'Stamp' (Cmd+T) to time the current line.\n"
        "Or write plain lyrics and click 'Tap Sync' to tap the rhythm while the song plays.",
        juce::Colour (0xff6e6a85));
    lyricEditor_.addKeyListener (this);
    addChildComponent (lyricEditor_);

    loadBtn_.onClick       = [this] { loadFile(); };
    saveBtn_.onClick       = [this] { saveFile(); };
    pasteBtn_.onClick      = [this] { pasteLyrics(); };
    editBtn_.onClick       = [this] { enterEditMode(); };
    editDoneBtn_.onClick   = [this] { finishEditMode (false); };
    editCancelBtn_.onClick = [this] { cancelEditMode(); };
    insertLineBtn_.onClick = [this] { editorInsertTimedLine(); };
    stampLineBtn_.onClick  = [this] { editorStampLine(); };
    editTapBtn_.onClick    = [this] { finishEditMode (true); };
    editBtn_.setTooltip ("Edit lyrics or write new lines directly");
    insertLineBtn_.setTooltip ("Insert a new line at Logic's playhead (Cmd+Return)");
    stampLineBtn_.setTooltip ("Stamp the current line with Logic's playhead time (Cmd+T)");
    editTapBtn_.setTooltip ("Save your text and start Tap Sync right away");
    editDoneBtn_.setTooltip ("Apply changes and return to karaoke view (Cmd+S)");
    tapSyncBtn_.onClick = [this] { toggleTapSync(); };
    tapFromBtn_.onClick = [this] { tapFromHere(); };
    earlierBtn_.onClick = [this] { restartTapFrom (tapFirstTarget_ - 1); };
    laterBtn_.onClick   = [this] { restartTapFrom (tapFirstTarget_ + 1); };
    earlierBtn_.setTooltip ("Start retiming one line earlier (Up arrow)");
    laterBtn_.setTooltip ("Start retiming one line later (Down arrow)");
    for (auto* b : { &earlierBtn_, &laterBtn_ })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    tapFromBtn_.setTooltip ("Retime from the line at the playhead onwards; earlier lines stay as they are");
    tapBtn_.onClick     = [this] { doTap(); };
    undoBtn_.onClick    = [this] { recorder_.undo(); refreshButtons(); };

    offsetSlider_.setSliderStyle (juce::Slider::LinearHorizontal);
    offsetSlider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    offsetSlider_.setRange (-5.0, 5.0, 0.05);
    offsetSlider_.setTextValueSuffix (" s");
    offsetSlider_.setDoubleClickReturnValue (true, 0.0);
    offsetSlider_.setTooltip ("Positive = lyrics appear earlier");
    offsetSlider_.setValue (proc_.model().userOffset(), juce::dontSendNotification);
    offsetSlider_.onValueChange = [this]
    {
        if (editing_)
    {
        const auto mmss = juce::String (karaoke::formatTimestamp (proc_.lyricTimeNow())).dropLastCharacters (3);
        const auto insLabel = "+ Line " + juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")) + mmss;
        const auto stLabel  = "Stamp "  + juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")) + mmss;
        if (insertLineBtn_.getButtonText() != insLabel) insertLineBtn_.setButtonText (insLabel);
        if (stampLineBtn_.getButtonText() != stLabel)   stampLineBtn_.setButtonText (stLabel);
    }

    if (proc_.isPlaylistMode()) applySectionOffset();
        else proc_.setUserOffset (offsetSlider_.getValue());
    };

    fontSlider_.setSliderStyle (juce::Slider::LinearHorizontal);
    fontSlider_.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    fontSlider_.setRange (0.5, 2.5, 0.05);
    fontSlider_.setDoubleClickReturnValue (true, 1.0);
    fontSlider_.setValue (proc_.getFontScale(), juce::dontSendNotification);
    fontSlider_.onValueChange = [this] { proc_.setFontScale ((float) fontSlider_.getValue()); };

    for (auto* c : std::initializer_list<juce::Component*> { &offsetSlider_, &fontSlider_, &offsetLabel_, &fontLabel_, &status_ })
        addAndMakeVisible (c);
    status_.setJustificationType (juce::Justification::centredRight);
    status_.setColour (juce::Label::textColourId, juce::Colours::grey);

    remoteToggle_.setTooltip ("Serve a karaoke page to iPad/iPhone browsers on this network");
    remoteToggle_.setWantsKeyboardFocus (false);
    remoteToggle_.onClick = [this] { proc_.setRemoteEnabled (remoteToggle_.getToggleState()); };
    remoteUrl_.setTooltip ("Open this address in Safari on your iPad/iPhone (click to copy)");
    remoteUrl_.setWantsKeyboardFocus (false);
    remoteUrl_.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    remoteUrl_.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff4fd1c5));
    remoteUrl_.onClick = [this]
    {
        const auto url = proc_.getRemoteUrl();
        if (url.isNotEmpty())
        {
            juce::SystemClipboard::copyTextToClipboard (url);
            remoteUrl_.setButtonText ("Copied!");
            juce::Timer::callAfterDelay (1200, [safe = juce::Component::SafePointer<KaraokeEditor> (this)]
            {
                if (safe != nullptr) safe->refreshRemote();
            });
        }
    };
    addAndMakeVisible (remoteToggle_);
    addAndMakeVisible (remoteUrl_);
    qrBtn_.setTooltip ("Show a scannable QR code for iPad / iPhone");
    qrBtn_.setWantsKeyboardFocus (false);
    qrBtn_.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2640));
    qrBtn_.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff4fd1c5));
    qrBtn_.onClick = [this] { showQrPopup(); };
    addAndMakeVisible (qrBtn_);
    refreshRemote();

    playlistToggle_.setTooltip ("Playlist mode: paste several songs into one LRC and adjust each song separately");
    rippleToggle_.setTooltip ("When shifting a song, move all following songs too");
    pasteAtBtn_.setTooltip ("Add the LRC in the clipboard as a new song starting at the playhead");
    plUndoBtn_.setTooltip ("Undo the last playlist edit");
    renameBtn_.setTooltip ("Rename the song under the playhead (or click its name, top-left)");
    for (auto* c : std::initializer_list<juce::Button*> { &playlistToggle_, &rippleToggle_, &pasteAtBtn_, &plUndoBtn_, &renameBtn_ })
    {
        c->setWantsKeyboardFocus (false);
        addAndMakeVisible (c);
    }
    pasteAtBtn_.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3260));
    playlistToggle_.setToggleState (proc_.isPlaylistMode(), juce::dontSendNotification);
    playlistToggle_.onClick = [this] { setPlaylistMode (playlistToggle_.getToggleState()); };
    rippleToggle_.onClick   = [this] { rebaseSection(); };
    pasteAtBtn_.onClick     = [this] { pasteAtPlayhead(); };
    plUndoBtn_.onClick      = [this] { undoPlaylist(); };
    renameBtn_.onClick      = [this] { renameCurrentSong(); };
    view_.onTitleClicked    = [this] { renameCurrentSong(); };
    view_.setPlaylist (proc_.isPlaylistMode());
    if (proc_.isPlaylistMode())
        rebaseSection();

    proc_.addChangeListener (this);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (480, 260, 2400, 1600);
    setSize (860, 440);

    refreshButtons();
    startTimerHz (60);
}

KaraokeEditor::~KaraokeEditor()
{
    lyricEditor_.removeKeyListener (this);
    proc_.removeChangeListener (this);
}

void KaraokeEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0d0c18));
}

void KaraokeEditor::paintOverChildren (juce::Graphics& g)
{
    if (! draggingFile_) return;
    auto area = getLocalBounds().reduced (10);
    g.setColour (juce::Colour (0xff0d0c18).withAlpha (0.82f));
    g.fillRoundedRectangle (area.toFloat(), 10.0f);
    g.setColour (juce::Colour (0xff4fd1c5));
    g.drawRoundedRectangle (area.toFloat(), 10.0f, 2.5f);
    g.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
    g.drawText ("Drop .lrc or .txt file to load", area, juce::Justification::centred);
}

bool KaraokeEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isLyricsFile (f)) return true;
    return false;
}

void KaraokeEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    draggingFile_ = true;
    repaint();
}

void KaraokeEditor::fileDragExit (const juce::StringArray&)
{
    draggingFile_ = false;
    repaint();
}

void KaraokeEditor::filesDropped (const juce::StringArray& files, int, int)
{
    draggingFile_ = false;
    repaint();
    if (recorder_.isActive()) return;
    if (editing_) cancelEditMode();
    for (const auto& path : files)
    {
        if (isLyricsFile (path))
        {
            const juce::File f (path);
            if (f.existsAsFile())
            {
                ingestText (f.loadFileAsString(), f.getFileName());
                return;
            }
        }
    }
}

void KaraokeEditor::showQrPopup()
{
    const auto url = proc_.getRemoteUrl();
    if (url.isEmpty()) return;
    juce::CallOutBox::launchAsynchronously (std::make_unique<QrPopup> (url), qrBtn_.getScreenBounds(), nullptr);
}

void KaraokeEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (26).reduced (6, 2);
    remoteToggle_.setBounds (top.removeFromLeft (80));
    const bool hasUrl = proc_.getRemoteUrl().isNotEmpty();
    qrBtn_.setVisible (hasUrl);
    if (hasUrl) qrBtn_.setBounds (top.removeFromLeft (38).reduced (2, 0));
    remoteUrl_.setBounds (top.removeFromLeft (juce::jmin (220, juce::jmax (0, top.getWidth() - 330))));

    const bool playlist = proc_.isPlaylistMode() && ! editing_;
    playlistToggle_.setVisible (! editing_);
    if (! editing_) playlistToggle_.setBounds (top.removeFromRight (80));
    for (auto* c : std::initializer_list<juce::Component*> { &rippleToggle_, &pasteAtBtn_, &plUndoBtn_, &renameBtn_ })
        c->setVisible (playlist);
    if (playlist)
    {
        rippleToggle_.setBounds (top.removeFromRight (72));
        plUndoBtn_.setBounds (top.removeFromRight (56).reduced (2, 0));
        renameBtn_.setBounds (top.removeFromRight (68).reduced (2, 0));
        pasteAtBtn_.setBounds (top.removeFromRight (150).reduced (2, 0));
    }
    auto bar = r.removeFromBottom (40).reduced (6);

    const bool tapping = recorder_.isActive();
    const bool normal = ! tapping && ! editing_;

    for (auto* b : { &loadBtn_, &pasteBtn_, &saveBtn_, &editBtn_ })
        b->setVisible (normal);
    if (normal)
    {
        loadBtn_.setBounds (bar.removeFromLeft (78).reduced (2, 0));
        pasteBtn_.setBounds (bar.removeFromLeft (64).reduced (2, 0));
        saveBtn_.setBounds (bar.removeFromLeft (78).reduced (2, 0));
        editBtn_.setBounds (bar.removeFromLeft (56).reduced (2, 0));
    }

    tapSyncBtn_.setVisible (! editing_);
    if (! editing_) tapSyncBtn_.setBounds (bar.removeFromLeft (86).reduced (2, 0));
    tapFromBtn_.setVisible (normal);
    if (normal) tapFromBtn_.setBounds (bar.removeFromLeft (104).reduced (2, 0));

    tapBtn_.setVisible (tapping);
    undoBtn_.setVisible (tapping);
    if (tapping)
    {
        tapBtn_.setBounds (bar.removeFromLeft (120).reduced (2, 0));
        undoBtn_.setBounds (bar.removeFromLeft (70).reduced (2, 0));
    }
    const bool picking = tapping && tapFromMode_ && recorder_.nextIndex() == 0;
    view_.setTapPickHint (picking);
    earlierBtn_.setVisible (picking);
    laterBtn_.setVisible (picking);
    if (picking)
    {
        earlierBtn_.setBounds (bar.removeFromLeft (40).reduced (2, 0));
        laterBtn_.setBounds (bar.removeFromLeft (40).reduced (2, 0));
    }

    for (auto* b : { &editDoneBtn_, &editCancelBtn_, &insertLineBtn_, &stampLineBtn_, &editTapBtn_ })
        b->setVisible (editing_);
    if (editing_)
    {
        editDoneBtn_.setBounds (bar.removeFromLeft (68).reduced (2, 0));
        editCancelBtn_.setBounds (bar.removeFromLeft (68).reduced (2, 0));
        insertLineBtn_.setBounds (bar.removeFromLeft (126).reduced (2, 0));
        stampLineBtn_.setBounds (bar.removeFromLeft (106).reduced (2, 0));
        editTapBtn_.setBounds (bar.removeFromLeft (86).reduced (2, 0));
    }

    status_.setBounds (bar.removeFromRight (118));
    for (auto* c : std::initializer_list<juce::Component*> { &fontSlider_, &fontLabel_, &offsetSlider_, &offsetLabel_ })
        c->setVisible (! editing_);
    if (! editing_)
    {
        fontSlider_.setBounds (bar.removeFromRight (76));
        fontLabel_.setBounds (bar.removeFromRight (34));
        offsetSlider_.setBounds (bar.removeFromRight (juce::jmin (190, juce::jmax (100, bar.getWidth() - 46))));
        offsetLabel_.setBounds (bar.removeFromRight (44));
    }

    view_.setVisible (! editing_);
    lyricEditor_.setVisible (editing_);
    view_.setBounds (r);
    lyricEditor_.setBounds (r.reduced (6, 2));
}

bool KaraokeEditor::keyPressed (const juce::KeyPress& key)
{
    if (recorder_.isActive())
    {
        if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey) { doTap(); return true; }
        if (key == juce::KeyPress::backspaceKey) { recorder_.undo(); refreshButtons(); return true; }
        if (key == juce::KeyPress::escapeKey) { recorder_.cancel(); tapSectionIdx_ = -1; tapNewSongAt_ = -1.0; refreshButtons(); return true; }
        if (tapFromMode_ && recorder_.nextIndex() == 0)
        {
            if (key == juce::KeyPress::upKey)   { restartTapFrom (tapFirstTarget_ - 1); return true; }
            if (key == juce::KeyPress::downKey) { restartTapFrom (tapFirstTarget_ + 1); return true; }
        }
    }
    if (! editing_ && ! undoStack_.empty() && key == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0))
    {
        undoPlaylist();
        return true;
    }
    return false;
}

bool KaraokeEditor::keyPressed (const juce::KeyPress& key, juce::Component* source)
{
    if (! editing_ || source != &lyricEditor_)
        return false;

    if (key == juce::KeyPress (juce::KeyPress::returnKey, juce::ModifierKeys::commandModifier, 0))
    {
        editorInsertTimedLine();
        return true;
    }
    if (key == juce::KeyPress ('t', juce::ModifierKeys::commandModifier, 0))
    {
        editorStampLine();
        return true;
    }
    if (key == juce::KeyPress ('s', juce::ModifierKeys::commandModifier, 0))
    {
        finishEditMode (false);
        return true;
    }
    return false;
}

void KaraokeEditor::enterEditMode()
{
    if (recorder_.isActive() || editing_) return;

    editing_ = true;
    const auto text = proc_.getLrcText().isNotEmpty() ? proc_.getLrcText() : plainText_;
    lyricEditor_.setText (text, false);

    if (proc_.getLrcText().isNotEmpty())
    {
        const auto utf8 = text.toStdString();
        const auto byteOffset = karaoke::findLineOffsetAtTime (utf8, proc_.lyricTimeNow());
        const int charOffset = juce::String::fromUTF8 (utf8.c_str(), (int) byteOffset).length();
        lyricEditor_.setCaretPosition (charOffset);
    }
    else
    {
        lyricEditor_.moveCaretToEnd();
    }

    refreshButtons();
    lyricEditor_.grabKeyboardFocus();
}

void KaraokeEditor::finishEditMode (bool startTapSync)
{
    if (! editing_) return;
    const auto text = lyricEditor_.getText();
    editing_ = false;

    if (text.trim().isEmpty())
    {
        if (proc_.getLrcText().isNotEmpty())
        {
            pushUndo (proc_.getLrcText());
            proc_.setLrcText ({});
        }
        plainText_.clear();
        rebaseSection();
    }
    else if (karaoke::looksLikeLrc (text.toStdString()))
    {
        plainText_.clear();
        if (text != proc_.getLrcText())
            pushUndo (proc_.getLrcText());
        proc_.setLrcText (text);

        bool hasHeaders = false;
        for (const auto& l : proc_.model().lyrics().lines)
            hasHeaders = hasHeaders || karaoke::isHeaderText (l.text);
        if (hasHeaders && ! proc_.isPlaylistMode())
            setPlaylistMode (true);
        else
            rebaseSection();
    }
    else
    {
        plainText_ = text;
    }

    refreshButtons();
    if (startTapSync)
        toggleTapSync();
    else
        grabKeyboardFocus();
}

void KaraokeEditor::cancelEditMode()
{
    if (! editing_) return;
    editing_ = false;
    refreshButtons();
    grabKeyboardFocus();
}

void KaraokeEditor::editorInsertTimedLine()
{
    if (! editing_) return;
    const auto text = lyricEditor_.getText();
    const int caret = lyricEditor_.getCaretPosition();
    const size_t bytePos = text.substring (0, caret).getNumBytesAsUTF8();
    size_t newBytePos = 0;
    const auto updated = karaoke::insertTimedLineAt (text.toStdString(), bytePos, proc_.lyricTimeNow(), newBytePos);
    lyricEditor_.setText (juce::String::fromUTF8 (updated.c_str()), false);
    lyricEditor_.setCaretPosition (juce::String::fromUTF8 (updated.c_str(), (int) newBytePos).length());
    lyricEditor_.grabKeyboardFocus();
}

void KaraokeEditor::editorStampLine()
{
    if (! editing_) return;
    const auto text = lyricEditor_.getText();
    const int caret = lyricEditor_.getCaretPosition();
    const size_t bytePos = text.substring (0, caret).getNumBytesAsUTF8();
    size_t newBytePos = 0;
    const auto updated = karaoke::stampLineAt (text.toStdString(), bytePos, proc_.lyricTimeNow(), newBytePos);
    lyricEditor_.setText (juce::String::fromUTF8 (updated.c_str()), false);
    lyricEditor_.setCaretPosition (juce::String::fromUTF8 (updated.c_str(), (int) newBytePos).length());
    lyricEditor_.grabKeyboardFocus();
}

void KaraokeEditor::timerCallback()
{
    view_.update (proc_.getHostTimeSeconds(), proc_.isHostPlaying());

    const auto t = juce::String (karaoke::formatTimestamp (proc_.getHostTimeSeconds()));
    const auto s = juce::String (proc_.isHostPlaying() ? juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")
                                                       : juce::CharPointer_UTF8 ("\xe2\x96\xa0 ")) + t;
    if (status_.getText() != s)
        status_.setText (s, juce::dontSendNotification);
    status_.setTooltip ("Logic processes this track " + juce::String (juce::roundToInt (proc_.getProcessingAheadSeconds() * 1000.0))
                        + " ms ahead of playback (compensated)");

    if (editing_)
    {
        const auto mmss = juce::String (karaoke::formatTimestamp (proc_.lyricTimeNow())).dropLastCharacters (3);
        const auto insLabel = "+ Line " + juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")) + mmss;
        const auto stLabel  = "Stamp "  + juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")) + mmss;
        if (insertLineBtn_.getButtonText() != insLabel) insertLineBtn_.setButtonText (insLabel);
        if (stampLineBtn_.getButtonText() != stLabel)   stampLineBtn_.setButtonText (stLabel);
    }

    if (proc_.isPlaylistMode())
    {
        const auto label = "Paste at " + juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 "))
                           + juce::String (karaoke::formatTimestamp (proc_.lyricTimeNow())).dropLastCharacters (3);
        if (pasteAtBtn_.getButtonText() != label)
            pasteAtBtn_.setButtonText (label);

        // Section offset always targets the song under the playhead.
        if (! recorder_.isActive() && ! offsetSlider_.isMouseButtonDown() && currentSectionIndex() != sectionIdx_)
            rebaseSection();
    }
}

int KaraokeEditor::currentSectionIndex() const
{
    const auto secs = karaoke::findSections (proc_.model().lyrics());
    if (secs.empty()) return -1;
    return juce::jmax (0, karaoke::sectionIndexAt (secs, proc_.lyricTimeNow()));
}

void KaraokeEditor::updateOffsetLabel()
{
    const bool playlist = proc_.isPlaylistMode();
    offsetLabel_.setText (playlist ? "Shift" : "Offset", juce::dontSendNotification);
    offsetSlider_.setTooltip (playlist ? "Shift the current song (positive = earlier). Edits the LRC; Cmd+Z to undo"
                                       : "Positive = lyrics appear earlier");
}

void KaraokeEditor::setLyricsFrom (const karaoke::Lyrics& l)
{
    proc_.setLrcText (juce::String::fromUTF8 (karaoke::toLrc (l).c_str()));
}

void KaraokeEditor::pushUndo (const juce::String& text)
{
    undoStack_.push_back (text);
    if (undoStack_.size() > 50)
        undoStack_.erase (undoStack_.begin());
}

void KaraokeEditor::undoPlaylist()
{
    if (undoStack_.empty()) return;
    const auto text = undoStack_.back();
    undoStack_.pop_back();
    proc_.setLrcText (text);
    rebaseSection();
    refreshButtons();
}

void KaraokeEditor::rebaseSection()
{
    sectionBase_ = proc_.getLrcText();
    sectionIdx_ = currentSectionIndex();
    sectionEditPushed_ = false;
    if (editing_)
    {
        const auto mmss = juce::String (karaoke::formatTimestamp (proc_.lyricTimeNow())).dropLastCharacters (3);
        const auto insLabel = "+ Line " + juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")) + mmss;
        const auto stLabel  = "Stamp "  + juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")) + mmss;
        if (insertLineBtn_.getButtonText() != insLabel) insertLineBtn_.setButtonText (insLabel);
        if (stampLineBtn_.getButtonText() != stLabel)   stampLineBtn_.setButtonText (stLabel);
    }

    if (proc_.isPlaylistMode())
        offsetSlider_.setValue (0.0, juce::dontSendNotification);
    updateOffsetLabel();
}

void KaraokeEditor::applySectionOffset()
{
    if (sectionIdx_ < 0) return;
    if (! sectionEditPushed_)
    {
        pushUndo (sectionBase_);
        sectionEditPushed_ = true;
    }
    const auto base = karaoke::parseLrc (sectionBase_.toStdString());
    setLyricsFrom (karaoke::shiftSection (base, sectionIdx_, -offsetSlider_.getValue(), rippleToggle_.getToggleState()));
}

void KaraokeEditor::renameCurrentSong()
{
    const auto& lyr = proc_.model().lyrics();
    const auto secs = karaoke::findSections (lyr);
    const int idx = currentSectionIndex();
    if (idx < 0) return;

    renameWindow_ = std::make_unique<juce::AlertWindow> ("Rename song", "Song name shown in the title card:",
                                                         juce::MessageBoxIconType::NoIcon);
    renameWindow_->addTextEditor ("title", juce::String::fromUTF8 (secs[(size_t) idx].title.c_str()));
    renameWindow_->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    renameWindow_->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    if (auto* ed = renameWindow_->getTextEditor ("title"))
        ed->selectAll();

    renameWindow_->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe = juce::Component::SafePointer<KaraokeEditor> (this), idx] (int result)
        {
            if (safe == nullptr || safe->renameWindow_ == nullptr) return;
            const auto title = safe->renameWindow_->getTextEditorContents ("title").trim();
            safe->renameWindow_.reset();
            if (result != 1 || title.isEmpty()) return;

            safe->pushUndo (safe->proc_.getLrcText());
            safe->setLyricsFrom (karaoke::renameSection (safe->proc_.model().lyrics(), idx, title.toStdString()));
            safe->rebaseSection();
            safe->refreshButtons();
        }), false);
}

void KaraokeEditor::setPlaylistMode (bool on)
{
    if (on && proc_.model().userOffset() != 0.0)
    {
        // Bake the single-song view offset into the file so the playlist LRC matches what you see.
        pushUndo (proc_.getLrcText());
        const auto baked = karaoke::shiftAll (proc_.model().lyrics(), -proc_.model().userOffset());
        proc_.setUserOffset (0.0);
        setLyricsFrom (baked);
    }
    proc_.setPlaylistMode (on);
    if (! on)
        offsetSlider_.setValue (proc_.model().userOffset(), juce::dontSendNotification);
    rebaseSection();
    refreshButtons();
}

void KaraokeEditor::pasteAtPlayhead()
{
    const auto clip = juce::SystemClipboard::getTextFromClipboard();
    const auto song = karaoke::parseLrc (clip.toStdString());
    if (song.empty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No timestamps found",
            "Copy an LRC with [mm:ss.xx] timestamps first (for example from lrclib.net).");
        return;
    }

    const auto& cur = proc_.model().lyrics();
    const double at = proc_.lyricTimeNow();
    const auto secs = karaoke::findSections (cur);
    const int idx = karaoke::sectionIndexAt (secs, at);
    const bool inside = idx >= 0 && at <= karaoke::sectionEndTime (cur, secs[(size_t) idx]) + 0.5;

    std::string title = song.title;
    if (title.empty()) title = "Song " + std::to_string (secs.size() + (inside ? 0 : 1));

    if (! inside)
    {
        commitInsert (song, at, title, -1);
        return;
    }

    const auto existing = secs[(size_t) idx].title.empty() ? std::string ("this song") : secs[(size_t) idx].title;
    const auto newTitle = song.title.empty() ? existing : song.title;
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle ("Playhead is inside \"" + juce::String::fromUTF8 (existing.c_str()) + "\"")
                                      .withMessage ("Insert the new song at the playhead, or replace that song (keeping its start time)?")
                                      .withButton ("Insert here")
                                      .withButton ("Replace")
                                      .withButton ("Cancel"),
        [safe = juce::Component::SafePointer<KaraokeEditor> (this), song, at, title, newTitle, idx] (int result)
        {
            if (safe == nullptr) return;
            if (result == 1) safe->commitInsert (song, at, title, -1);
            else if (result == 2) safe->commitInsert (song, at, newTitle, idx);
        });
}

void KaraokeEditor::commitInsert (const karaoke::Lyrics& song, double at, const std::string& title, int replaceIdx)
{
    const auto cur = proc_.model().lyrics();
    const auto res = karaoke::insertSong (cur, song, at, title, replaceIdx);

    auto finish = [this] (const karaoke::Lyrics& l)
    {
        pushUndo (proc_.getLrcText());
        setLyricsFrom (l);
        rebaseSection();
        refreshButtons();
    };

    if (res.overlap <= 0.0)
    {
        finish (res.lyrics);
        return;
    }

    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle ("Songs overlap")
                                      .withMessage ("The new song runs " + juce::String (res.overlap, 1)
                                                    + " s into the next one. Push the following songs later?")
                                      .withButton ("Push later songs")
                                      .withButton ("Keep overlap"),
        [safe = juce::Component::SafePointer<KaraokeEditor> (this), cur, song, at, title, replaceIdx, res, finish] (int result)
        {
            if (safe == nullptr) return;
            if (result == 1) finish (karaoke::insertSong (cur, song, at, title, replaceIdx, res.overlap).lyrics);
            else finish (res.lyrics);
        });
}

void KaraokeEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    view_.setFontScale (proc_.getFontScale());
    view_.setPlaylist (proc_.isPlaylistMode());
    playlistToggle_.setToggleState (proc_.isPlaylistMode(), juce::dontSendNotification);
    if (! proc_.isPlaylistMode())
        offsetSlider_.setValue (proc_.model().userOffset(), juce::dontSendNotification);
    fontSlider_.setValue (proc_.getFontScale(), juce::dontSendNotification);
    refreshRemote();
    refreshButtons();
    view_.repaint();
}

void KaraokeEditor::refreshRemote()
{
    remoteToggle_.setToggleState (proc_.isRemoteEnabled(), juce::dontSendNotification);
    const auto url = proc_.getRemoteUrl();
    remoteUrl_.setButtonText (url.isNotEmpty() ? url
                                               : (proc_.isRemoteEnabled() ? "Remote unavailable (ports busy)" : ""));
    remoteUrl_.setEnabled (url.isNotEmpty());
    qrBtn_.setVisible (url.isNotEmpty());
}

void KaraokeEditor::refreshButtons()
{
    const bool tapping = recorder_.isActive();
    tapSyncBtn_.setButtonText (tapping ? (recorder_.isComplete() ? "Finish" : "Stop") : "Tap Sync");
    tapBtn_.setEnabled (tapping && ! recorder_.isComplete());
    undoBtn_.setEnabled (tapping && recorder_.nextIndex() > 0);
    plUndoBtn_.setEnabled (! undoStack_.empty());
    saveBtn_.setEnabled (proc_.getLrcText().isNotEmpty());
    tapFromBtn_.setEnabled (! proc_.model().lyrics().empty());
    view_.setHasDraft (plainText_.trim().isNotEmpty());
    resized();
    view_.repaint();
}

void KaraokeEditor::ingestText (const juce::String& text, const juce::String& source)
{
    if (karaoke::looksLikeLrc (text.toStdString()))
    {
        plainText_.clear();
        if (editing_)
    {
        const auto mmss = juce::String (karaoke::formatTimestamp (proc_.lyricTimeNow())).dropLastCharacters (3);
        const auto insLabel = "+ Line " + juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")) + mmss;
        const auto stLabel  = "Stamp "  + juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")) + mmss;
        if (insertLineBtn_.getButtonText() != insLabel) insertLineBtn_.setButtonText (insLabel);
        if (stampLineBtn_.getButtonText() != stLabel)   stampLineBtn_.setButtonText (stLabel);
    }

    if (proc_.isPlaylistMode())
            pushUndo (proc_.getLrcText());
        proc_.setLrcText (text);

        // A file that already contains song headers is a playlist: switch the mode on for it.
        bool hasHeaders = false;
        for (const auto& l : proc_.model().lyrics().lines)
            hasHeaders = hasHeaders || karaoke::isHeaderText (l.text);
        if (hasHeaders && ! proc_.isPlaylistMode())
            setPlaylistMode (true);
        else
            rebaseSection();
    }
    else if (text.trim().isNotEmpty())
    {
        plainText_ = text;
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No timestamps found",
            source + " has no [mm:ss.xx] timestamps. Press \"Tap Sync\", play the song in Logic and tap each line."
                + (proc_.isPlaylistMode() ? "\n\nPlaylist mode: it will be added as a new song starting where you press Tap Sync." : ""));
    }
    refreshButtons();
}

void KaraokeEditor::loadFile()
{
    chooser_ = std::make_unique<juce::FileChooser> ("Open lyrics", juce::File(), "*.lrc;*.txt");
    chooser_->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile())
                ingestText (f.loadFileAsString(), f.getFileName());
        });
}

void KaraokeEditor::saveFile()
{
    chooser_ = std::make_unique<juce::FileChooser> ("Save lyrics", juce::File(), "*.lrc");
    chooser_->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (! f.hasFileExtension ("lrc")) f = f.withFileExtension ("lrc");
            if (! f.replaceWithText (proc_.getLrcText()))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Save failed",
                                                        "Could not write " + f.getFullPathName());
        });
}

void KaraokeEditor::pasteLyrics()
{
    ingestText (juce::SystemClipboard::getTextFromClipboard(), "The clipboard");
}

void KaraokeEditor::toggleTapSync()
{
    if (recorder_.isActive())
    {
        if (recorder_.nextIndex() > 0 && tapNewSongAt_ >= 0.0)
        {
            // Playlist + plain text: the tapped lines become a new song starting where Tap Sync began.
            const double at = tapNewSongAt_;
            karaoke::Lyrics song;
            for (auto l : recorder_.result().lines)
            {
                l.time = juce::jmax (0.0, proc_.hostToLyricTime (l.time) - at);
                song.lines.push_back (l);
            }
            const auto secs = karaoke::findSections (proc_.model().lyrics());
            plainText_.clear();
            commitInsert (song, at, "Song " + std::to_string (secs.size() + 1), -1);
        }
        else if (recorder_.nextIndex() > 0 && tapSectionIdx_ >= 0)
        {
            // Playlist: retime only this song. Untapped lines are kept (see applySectionTaps).
            std::vector<double> taps;
            for (const auto& l : recorder_.result().lines)
                taps.push_back (proc_.hostToLyricTime (l.time));
            const int idx = tapSectionIdx_;
            const auto retimed = karaoke::applySectionTapsFrom (karaoke::parseLrc (tapBaseText_.toStdString()), idx,
                                                                tapFirstTarget_, taps);
            const double overlap = karaoke::sectionOverlap (retimed, idx);
            const auto baseText = tapBaseText_;

            auto finish = [this, baseText] (const karaoke::Lyrics& l)
            {
                pushUndo (baseText);
                setLyricsFrom (l);
                rebaseSection();
                refreshButtons();
            };

            if (overlap <= 0.0)
            {
                finish (retimed);
            }
            else
            {
                juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                  .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                  .withTitle ("Songs overlap")
                                                  .withMessage ("The retimed song runs " + juce::String (overlap, 1)
                                                                + " s into the next one. Push the following songs later?")
                                                  .withButton ("Push later songs")
                                                  .withButton ("Keep overlap"),
                    [safe = juce::Component::SafePointer<KaraokeEditor> (this), retimed, idx, overlap, finish] (int result)
                    {
                        if (safe == nullptr) return;
                        finish (result == 1 ? karaoke::shiftSection (retimed, idx + 1, overlap, true) : retimed);
                    });
            }
        }
        else if (recorder_.nextIndex() > 0)
        {
            auto result = recorder_.result();
            const auto current = proc_.model().lyrics();
            result.title = current.title;
            result.artist = current.artist;
            proc_.setLrcText (juce::String::fromUTF8 (karaoke::toLrc (result).c_str()));
            plainText_.clear();
        }
        recorder_.cancel();
        tapSectionIdx_ = -1;
        tapNewSongAt_ = -1.0;
    }
    else
    {
        juce::String source = plainText_;
        tapSectionIdx_ = -1;
        tapNewSongAt_ = -1.0;
        tapFirstTarget_ = 0;
        tapFromMode_ = false;
        view_.setTapAnchor ({});
        if (proc_.isPlaylistMode() && source.isNotEmpty())
        {
            tapNewSongAt_ = proc_.lyricTimeNow();  // plain text in a playlist = new song here
        }
        else if (proc_.isPlaylistMode())
        {
            const auto& lyr = proc_.model().lyrics();
            const int idx = currentSectionIndex();
            if (idx >= 0)
            {
                for (const int i : karaoke::sectionTapTargets (lyr, idx))
                    source << juce::String::fromUTF8 (lyr.lines[(size_t) i].text.c_str()) << "\n";
                tapSectionIdx_ = idx;
                tapBaseText_ = proc_.getLrcText();
            }
        }
        if (source.isEmpty())
            source = proc_.getLrcText();  // re-sync existing lyrics
        if (source.trim().isEmpty())
            source = juce::SystemClipboard::getTextFromClipboard();

        recorder_.start (source.toStdString());
        if (! recorder_.isActive())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No lyrics",
                                                    "Load or copy some lyrics first.");
        grabKeyboardFocus();
    }
    refreshButtons();
}

void KaraokeEditor::tapFromHere()
{
    if (recorder_.isActive()) return;

    const auto& lyr = proc_.model().lyrics();
    const int idx = currentSectionIndex();
    if (idx < 0 || karaoke::sectionTapTargets (lyr, idx).empty()) return;

    // Start with the line AFTER the one showing: what you see in yellow stays as it is.
    const int first = karaoke::tapStartAfterCurrent (lyr, idx, proc_.lyricTimeNow());
    if (first < 0)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Nothing to retime",
            "The line showing is the last one of this song. Move the playhead back a little and try again.");
        return;
    }
    tapSectionIdx_ = idx;
    tapNewSongAt_ = -1.0;
    tapBaseText_ = proc_.getLrcText();
    restartTapFrom (first);
    grabKeyboardFocus();
}

void KaraokeEditor::restartTapFrom (int first)
{
    const auto base = karaoke::parseLrc (tapBaseText_.toStdString());
    const auto targets = karaoke::sectionTapTargets (base, tapSectionIdx_);
    if (targets.empty()) return;
    first = juce::jlimit (0, (int) targets.size() - 1, first);

    juce::String source;
    for (size_t k = (size_t) first; k < targets.size(); ++k)
        source << juce::String::fromUTF8 (base.lines[(size_t) targets[k]].text.c_str()) << "\n";

    tapFirstTarget_ = first;
    tapFromMode_ = true;
    view_.setTapAnchor (first > 0 ? juce::String::fromUTF8 (base.lines[(size_t) targets[(size_t) first - 1]].text.c_str())
                                  : juce::String());
    recorder_.start (source.toStdString());
    refreshButtons();
}

void KaraokeEditor::doTap()
{
    recorder_.tap (proc_.getHostTimeSeconds());
    refreshButtons();
}
