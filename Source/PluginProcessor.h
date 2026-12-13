#pragma once

#include "LyricsModel.h"
#include "RemoteServer.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

/** MIDI FX processor: passes MIDI through untouched and publishes the host playhead for the editor. */
class KaraokeProcessor : public juce::AudioProcessor,
                         public juce::ChangeBroadcaster
{
public:
    KaraokeProcessor();
    ~KaraokeProcessor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int) override { sampleRate_.store (sampleRate); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Playhead (written on audio thread, read on message thread)
    double getHostTimeSeconds() const;          // position you are HEARING now (compensates Logic's look-ahead)
    double getProcessingAheadSeconds() const;   // how far ahead Logic processes this track (diagnostics)
    bool isHostPlaying() const { return playing_.load(); }

    // Lyrics/state (message thread only). Changes trigger sendChangeMessage().
    void setLrcText (const juce::String& text);
    const juce::String& getLrcText() const { return lrcText_; }
    const karaoke::LyricsModel& model() const { return model_; }

    void setUserOffset (double seconds);
    void setFontScale (float scale);
    float getFontScale() const { return fontScale_; }

    // Playlist mode (UI option; lyrics stay a single LRC with "♫ Title ♫" section headers).
    void setPlaylistMode (bool on);
    bool isPlaylistMode() const { return playlistMode_; }

    /** Current playhead position on the lyric timeline (host time + file offset + user offset). */
    double lyricTimeNow() const;
    double hostToLyricTime (double hostSeconds) const;
    // Browser remote view (http://<mac-ip>:<port>) for iPad/iPhone on the same network.
    static constexpr int kRemoteBasePort = 8765;
    void setRemoteEnabled (bool enabled);
    bool isRemoteEnabled() const { return remoteEnabled_; }
    /** e.g. "http://192.168.1.20:8765" or empty if not listening. */
    juce::String getRemoteUrl() const;

private:
    RemoteServer::Response serveRemote (const std::string& path);
    void publishLyricsForRemote();

    std::atomic<double> hostTime_ { 0.0 };
    std::atomic<std::int64_t> blockHostNs_ { 0 };  // system time when the last block will be heard (0 = unknown)
    std::atomic<double> aheadSeconds_ { 0.0 };
    std::atomic<double> sampleRate_ { 44100.0 };
    std::atomic<bool> playing_ { false };

    juce::String lrcText_;
    karaoke::LyricsModel model_;
    float fontScale_ = 1.0f;
    bool playlistMode_ = false;

    bool remoteEnabled_ = true;
    juce::CriticalSection remoteLock_;
    std::string remoteLyricsJson_;
    std::atomic<int> remoteVersion_ { 0 };
    RemoteServer remote_ { [this] (const std::string& p) { return serveRemote (p); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaraokeProcessor)
};
