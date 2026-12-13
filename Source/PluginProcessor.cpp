#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "RemoteJson.h"
#include "RemotePage.h"

KaraokeProcessor::KaraokeProcessor()
    : AudioProcessor (BusesProperties())
{
    publishLyricsForRemote();
    setRemoteEnabled (true);
}

KaraokeProcessor::~KaraokeProcessor()
{
    remote_.stop();  // must stop before members used by the handler are destroyed
}

void KaraokeProcessor::publishLyricsForRemote()
{
    auto json = karaoke::makeLyricsJson (model_.lyrics(), model_.userOffset(), remoteVersion_.load() + 1);
    const juce::ScopedLock sl (remoteLock_);
    remoteLyricsJson_ = std::move (json);
    ++remoteVersion_;
}

RemoteServer::Response KaraokeProcessor::serveRemote (const std::string& path)
{
    RemoteServer::Response r;
    if (path == "/" || path == "/index.html")
    {
        r.contentType = "text/html; charset=utf-8";
        r.body = kRemotePageHtml;
    }
    else if (path == "/state")
    {
        r.contentType = "application/json";
        r.body = karaoke::makeStateJson (hostTime_.load(), playing_.load(), remoteVersion_.load());
    }
    else if (path == "/lyrics")
    {
        r.contentType = "application/json";
        const juce::ScopedLock sl (remoteLock_);
        r.body = remoteLyricsJson_;
    }
    else
    {
        r.status = 404;
        r.body = "Not found";
    }
    return r;
}

void KaraokeProcessor::setRemoteEnabled (bool enabled)
{
    remoteEnabled_ = enabled;
    if (enabled && ! remote_.isListening())
        remote_.start (kRemoteBasePort);
    else if (! enabled)
        remote_.stop();
    sendChangeMessage();
}

juce::String KaraokeProcessor::getRemoteUrl() const
{
    if (! remote_.isListening())
        return {};
    return "http://" + juce::IPAddress::getLocalAddress().toString() + ":" + juce::String (remote_.getPort());
}

void KaraokeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // MIDI passes through unchanged; there is no audio to process.
    buffer.clear();

    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            if (const auto secs = pos->getTimeInSeconds())
                hostTime_.store (*secs);
            else if (const auto samples = pos->getTimeInSamples())
                hostTime_.store ((double) *samples / juce::jmax (1.0, sampleRate_.load()));

            playing_.store (pos->getIsPlaying());
        }
    }
}

juce::AudioProcessorEditor* KaraokeProcessor::createEditor()
{
    return new KaraokeEditor (*this);
}

void KaraokeProcessor::setLrcText (const juce::String& text)
{
    lrcText_ = text;
    model_.setLyrics (karaoke::parseLrc (text.toStdString()));
    publishLyricsForRemote();
    sendChangeMessage();
}

void KaraokeProcessor::setUserOffset (double seconds)
{
    model_.setUserOffset (seconds);
    publishLyricsForRemote();
    sendChangeMessage();
}

void KaraokeProcessor::setPlaylistMode (bool on)
{
    playlistMode_ = on;
    sendChangeMessage();
}

double KaraokeProcessor::hostToLyricTime (double hostSeconds) const
{
    return hostSeconds + model_.lyrics().offsetSeconds + model_.userOffset();
}

double KaraokeProcessor::lyricTimeNow() const
{
    return hostToLyricTime (hostTime_.load());
}

void KaraokeProcessor::setFontScale (float scale)
{
    fontScale_ = juce::jlimit (0.5f, 2.5f, scale);
    sendChangeMessage();
}

void KaraokeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("KaraokeState");
    xml.setAttribute ("version", 1);
    xml.setAttribute ("offset", model_.userOffset());
    xml.setAttribute ("fontScale", (double) fontScale_);
    xml.setAttribute ("remote", remoteEnabled_);
    xml.setAttribute ("playlist", playlistMode_);
    xml.createNewChildElement ("Lyrics")->addTextElement (lrcText_);
    copyXmlToBinary (xml, destData);
}

void KaraokeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("KaraokeState"))
        return;

    const auto offset = xml->getDoubleAttribute ("offset", 0.0);
    const auto scale = (float) xml->getDoubleAttribute ("fontScale", 1.0);
    const auto remote = xml->getBoolAttribute ("remote", true);
    const auto playlist = xml->getBoolAttribute ("playlist", false);
    juce::String lyrics;
    if (auto* l = xml->getChildByName ("Lyrics"))
        lyrics = l->getAllSubText();

    auto apply = [this, offset, scale, lyrics, remote, playlist]
    {
        playlistMode_ = playlist;
        model_.setUserOffset (offset);
        if (remote != remoteEnabled_) setRemoteEnabled (remote);
        fontScale_ = juce::jlimit (0.5f, 2.5f, scale);
        setLrcText (lyrics);
    };

    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
        apply();
    else
        juce::MessageManager::callAsync (apply);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KaraokeProcessor();
}
