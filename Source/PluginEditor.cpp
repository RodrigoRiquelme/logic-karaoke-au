#include "PluginEditor.h"

KaraokeEditor::KaraokeEditor (KaraokeProcessor& p)
    : AudioProcessorEditor (p), proc_ (p)
{
    view_.setModel (&proc_.model());
    view_.setRecorder (&recorder_);
    view_.setFontScale (proc_.getFontScale());
    addAndMakeVisible (view_);

    for (auto* b : { &loadBtn_, &pasteBtn_, &saveBtn_, &tapSyncBtn_, &tapBtn_, &undoBtn_ })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    tapBtn_.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1f7a73));

    loadBtn_.onClick    = [this] { loadFile(); };
    saveBtn_.onClick    = [this] { saveFile(); };
    pasteBtn_.onClick   = [this] { pasteLyrics(); };
    tapSyncBtn_.onClick = [this] { toggleTapSync(); };
    tapBtn_.onClick     = [this] { doTap(); };
    undoBtn_.onClick    = [this] { recorder_.undo(); refreshButtons(); };

    offsetSlider_.setSliderStyle (juce::Slider::LinearHorizontal);
    offsetSlider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    offsetSlider_.setRange (-5.0, 5.0, 0.05);
    offsetSlider_.setTextValueSuffix (" s");
    offsetSlider_.setDoubleClickReturnValue (true, 0.0);
    offsetSlider_.setTooltip ("Positive = lyrics appear earlier");
    offsetSlider_.setValue (proc_.model().userOffset(), juce::dontSendNotification);
    offsetSlider_.onValueChange = [this] { proc_.setUserOffset (offsetSlider_.getValue()); };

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
    refreshRemote();

    proc_.addChangeListener (this);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (480, 260, 2400, 1600);
    setSize (760, 440);

    refreshButtons();
    startTimerHz (60);
}

KaraokeEditor::~KaraokeEditor()
{
    proc_.removeChangeListener (this);
}

void KaraokeEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0d0c18));
}

void KaraokeEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (26).reduced (6, 2);
    remoteToggle_.setBounds (top.removeFromLeft (80));
    remoteUrl_.setBounds (top.removeFromLeft (260));
    auto bar = r.removeFromBottom (40).reduced (6);

    const bool tapping = recorder_.isActive();
    for (auto* b : { &loadBtn_, &pasteBtn_, &saveBtn_ })
    {
        b->setVisible (! tapping);
        if (! tapping) b->setBounds (bar.removeFromLeft (84).reduced (2, 0));
    }
    tapSyncBtn_.setBounds (bar.removeFromLeft (92).reduced (2, 0));
    tapBtn_.setVisible (tapping);
    undoBtn_.setVisible (tapping);
    if (tapping)
    {
        tapBtn_.setBounds (bar.removeFromLeft (120).reduced (2, 0));
        undoBtn_.setBounds (bar.removeFromLeft (70).reduced (2, 0));
    }

    status_.setBounds (bar.removeFromRight (130));
    fontSlider_.setBounds (bar.removeFromRight (80));
    fontLabel_.setBounds (bar.removeFromRight (36));
    offsetSlider_.setBounds (bar.removeFromRight (juce::jmin (200, juce::jmax (100, bar.getWidth() - 50))));
    offsetLabel_.setBounds (bar.removeFromRight (48));

    view_.setBounds (r);
}

bool KaraokeEditor::keyPressed (const juce::KeyPress& key)
{
    if (recorder_.isActive())
    {
        if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey) { doTap(); return true; }
        if (key == juce::KeyPress::backspaceKey) { recorder_.undo(); refreshButtons(); return true; }
        if (key == juce::KeyPress::escapeKey) { recorder_.cancel(); refreshButtons(); return true; }
    }
    return false;
}

void KaraokeEditor::timerCallback()
{
    view_.update (proc_.getHostTimeSeconds());

    const auto t = juce::String (karaoke::formatTimestamp (proc_.getHostTimeSeconds()));
    const auto s = juce::String (proc_.isHostPlaying() ? juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")
                                                       : juce::CharPointer_UTF8 ("\xe2\x96\xa0 ")) + t;
    if (status_.getText() != s)
        status_.setText (s, juce::dontSendNotification);
}

void KaraokeEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    view_.setFontScale (proc_.getFontScale());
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
}

void KaraokeEditor::refreshButtons()
{
    const bool tapping = recorder_.isActive();
    tapSyncBtn_.setButtonText (tapping ? (recorder_.isComplete() ? "Finish" : "Stop") : "Tap Sync");
    tapBtn_.setEnabled (tapping && ! recorder_.isComplete());
    undoBtn_.setEnabled (tapping && recorder_.nextIndex() > 0);
    saveBtn_.setEnabled (proc_.getLrcText().isNotEmpty());
    resized();
    view_.repaint();
}

void KaraokeEditor::ingestText (const juce::String& text, const juce::String& source)
{
    if (karaoke::looksLikeLrc (text.toStdString()))
    {
        plainText_.clear();
        proc_.setLrcText (text);
    }
    else if (text.trim().isNotEmpty())
    {
        plainText_ = text;
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No timestamps found",
            source + " has no [mm:ss.xx] timestamps. Press \"Tap Sync\", play the song in Logic and tap each line.");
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
        if (recorder_.nextIndex() > 0)
        {
            auto result = recorder_.result();
            const auto current = proc_.model().lyrics();
            result.title = current.title;
            result.artist = current.artist;
            proc_.setLrcText (juce::String::fromUTF8 (karaoke::toLrc (result).c_str()));
            plainText_.clear();
        }
        recorder_.cancel();
    }
    else
    {
        juce::String source = plainText_;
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

void KaraokeEditor::doTap()
{
    recorder_.tap (proc_.getHostTimeSeconds());
    refreshButtons();
}
