#pragma once

#include "LyricsView.h"
#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

class KaraokeEditor : public juce::AudioProcessorEditor,
                      private juce::Timer,
                      private juce::ChangeListener
{
public:
    explicit KaraokeEditor (KaraokeProcessor&);
    ~KaraokeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    void loadFile();
    void saveFile();
    void pasteLyrics();
    void ingestText (const juce::String& text, const juce::String& source);
    void toggleTapSync();
    void doTap();
    void refreshButtons();

    KaraokeProcessor& proc_;
    LyricsView view_;
    karaoke::TapSyncRecorder recorder_;
    juce::String plainText_;  // lyrics without timestamps, waiting for tap sync

    juce::TextButton loadBtn_ { "Load .lrc" }, pasteBtn_ { "Paste" }, saveBtn_ { "Save .lrc" },
                     tapSyncBtn_ { "Tap Sync" }, tapBtn_ { "TAP" }, undoBtn_ { "Undo" };
    juce::Slider offsetSlider_, fontSlider_;
    juce::Label offsetLabel_ { {}, "Offset" }, fontLabel_ { {}, "Size" }, status_;
    juce::ToggleButton remoteToggle_ { "Remote" };
    juce::TextButton remoteUrl_;  // click to copy URL
    void refreshRemote();
    std::unique_ptr<juce::FileChooser> chooser_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaraokeEditor)
};
