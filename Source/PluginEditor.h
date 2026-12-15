#pragma once

#include "LyricsView.h"
#include "Playlist.h"
#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

class KaraokeEditor : public juce::AudioProcessorEditor,
                      public juce::FileDragAndDropTarget,
                      private juce::Timer,
                      private juce::ChangeListener,
                      private juce::KeyListener
{
public:
    explicit KaraokeEditor (KaraokeProcessor&);
    ~KaraokeEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;

    void loadFile();
    void saveFile();
    void pasteLyrics();
    void ingestText (const juce::String& text, const juce::String& source);
    void toggleTapSync();
    void tapFromHere();
    void doTap();
    void refreshButtons();

    KaraokeProcessor& proc_;
    LyricsView view_;
    karaoke::TapSyncRecorder recorder_;
    juce::String plainText_;  // lyrics without timestamps, waiting for tap sync

    juce::TextButton loadBtn_ { "Load .lrc" }, pasteBtn_ { "Paste" }, saveBtn_ { "Save .lrc" },
                     editBtn_ { "Edit" }, tapSyncBtn_ { "Tap Sync" }, tapFromBtn_ { "Tap from here" },
                     earlierBtn_ { juce::CharPointer_UTF8 ("\xe2\x96\xb2") }, laterBtn_ { juce::CharPointer_UTF8 ("\xe2\x96\xbc") }, tapBtn_ { "TAP" }, undoBtn_ { "Undo" };

    // Built-in lyric editor (Edit mode)
    bool editing_ = false;
    juce::TextEditor lyricEditor_;
    juce::TextButton editDoneBtn_ { "Done" }, editCancelBtn_ { "Cancel" },
                     insertLineBtn_ { "+ Line" }, stampLineBtn_ { "Stamp" }, editTapBtn_ { "Tap Sync" };
    void enterEditMode();
    void finishEditMode (bool startTapSync);
    void cancelEditMode();
    void editorInsertTimedLine();
    void editorStampLine();
    juce::Slider offsetSlider_, fontSlider_;
    juce::Label offsetLabel_ { {}, "Offset" }, fontLabel_ { {}, "Size" }, status_;
    juce::ToggleButton remoteToggle_ { "Remote" };
    juce::TextButton remoteUrl_;  // click to copy URL
    juce::TextButton qrBtn_ { "QR" };
    bool draggingFile_ = false;
    void refreshRemote();
    void showQrPopup();

    // Playlist mode
    juce::ToggleButton playlistToggle_ { "Playlist" }, rippleToggle_ { "Ripple" };
    juce::TextButton pasteAtBtn_ { "Paste at playhead" }, plUndoBtn_ { "Undo" }, renameBtn_ { "Rename" };
    std::unique_ptr<juce::AlertWindow> renameWindow_;
    void renameCurrentSong();
    std::vector<juce::String> undoStack_;
    juce::String sectionBase_;   // LRC text before the current section-offset edit
    int sectionIdx_ = -1;
    bool sectionEditPushed_ = false;
    int tapSectionIdx_ = -1;
    int tapFirstTarget_ = 0;      // first line to retime (Tap from here)
    bool tapFromMode_ = false;
    void restartTapFrom (int first);
    double tapNewSongAt_ = -1.0;  // playlist: lyric time where a plain-text Tap Sync song starts
    juce::String tapBaseText_;

    void setPlaylistMode (bool on);
    void rebaseSection();
    int currentSectionIndex() const;
    void applySectionOffset();
    void pushUndo (const juce::String& text);
    void undoPlaylist();
    void pasteAtPlayhead();
    void commitInsert (const karaoke::Lyrics& song, double at, const std::string& title, int replaceIdx);
    void setLyricsFrom (const karaoke::Lyrics& l);
    void updateOffsetLabel();
    std::unique_ptr<juce::FileChooser> chooser_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaraokeEditor)
};
