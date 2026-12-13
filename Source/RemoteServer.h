#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>

/** Minimal read-only HTTP/1.1 server (GET only, Connection: close) on a background thread. */
class RemoteServer : private juce::Thread
{
public:
    struct Response
    {
        int status = 200;
        std::string contentType = "text/plain; charset=utf-8";
        std::string body;
    };

    /** Called on the server thread with the request path (query string stripped). Must be thread-safe. */
    using Handler = std::function<Response (const std::string& path)>;

    explicit RemoteServer (Handler handler);
    ~RemoteServer() override;

    /** Tries firstPort, firstPort+1, ... Returns true once listening. */
    bool start (int firstPort, int attempts = 10);
    void stop();

    bool isListening() const { return port_.load() != 0; }
    int getPort() const { return port_.load(); }

    /** Parses "GET /path?x HTTP/1.1" -> "/path". Empty string if not a valid GET. */
    static std::string parseRequestPath (const std::string& request);

private:
    void run() override;
    void serveClient (juce::StreamingSocket& client);

    Handler handler_;
    std::unique_ptr<juce::StreamingSocket> listener_;
    std::atomic<int> port_ { 0 };

    JUCE_DECLARE_NON_COPYABLE (RemoteServer)
};
