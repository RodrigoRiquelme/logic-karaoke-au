#include "RemoteServer.h"

namespace
{
const char* statusText (int status)
{
    switch (status)
    {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        default:  return "Error";
    }
}

bool writeAll (juce::StreamingSocket& s, const std::string& data)
{
    size_t sent = 0;
    while (sent < data.size())
    {
        const int n = s.write (data.data() + sent, (int) (data.size() - sent));
        if (n <= 0) return false;
        sent += (size_t) n;
    }
    return true;
}
} // namespace

RemoteServer::RemoteServer (Handler handler)
    : juce::Thread ("Karaoke Remote Server"), handler_ (std::move (handler))
{
}

RemoteServer::~RemoteServer()
{
    stop();
}

bool RemoteServer::start (int firstPort, int attempts)
{
    stop();
    for (int p = firstPort; p < firstPort + attempts; ++p)
    {
        auto sock = std::make_unique<juce::StreamingSocket>();
        if (sock->createListener (p))
        {
            listener_ = std::move (sock);
            port_.store (p);
            startThread();
            return true;
        }
    }
    return false;
}

void RemoteServer::stop()
{
    signalThreadShouldExit();
    stopThread (2000);
    if (listener_ != nullptr)
        listener_->close();
    listener_.reset();
    port_.store (0);
}

std::string RemoteServer::parseRequestPath (const std::string& request)
{
    const auto lineEnd = request.find ("\r\n");
    const auto line = request.substr (0, lineEnd);
    if (line.rfind ("GET ", 0) != 0)
        return {};

    const auto sp = line.find (' ', 4);
    if (sp == std::string::npos)
        return {};

    auto path = line.substr (4, sp - 4);
    const auto q = path.find_first_of ("?#");
    if (q != std::string::npos) path.resize (q);
    return (! path.empty() && path[0] == '/') ? path : std::string();
}

void RemoteServer::run()
{
    while (! threadShouldExit())
    {
        const int ready = listener_->waitUntilReady (true, 200);
        if (ready < 0) break;
        if (ready == 0) continue;

        std::unique_ptr<juce::StreamingSocket> client (listener_->waitForNextConnection());
        if (client != nullptr && ! threadShouldExit())
            serveClient (*client);
    }
}

void RemoteServer::serveClient (juce::StreamingSocket& client)
{
    std::string request;
    char buf[2048];

    while (request.find ("\r\n\r\n") == std::string::npos && request.size() < 16384)
    {
        if (client.waitUntilReady (true, 1000) <= 0) return;
        const int n = client.read (buf, (int) sizeof (buf), false);
        if (n <= 0) return;
        request.append (buf, (size_t) n);
    }

    Response res;
    const auto path = parseRequestPath (request);
    if (path.empty())
    {
        res.status = request.rfind ("GET", 0) == 0 ? 400 : 405;
        res.body = statusText (res.status);
    }
    else
    {
        res = handler_ (path);
    }

    std::string out = "HTTP/1.1 " + std::to_string (res.status) + " " + statusText (res.status) + "\r\n"
                      "Content-Type: " + res.contentType + "\r\n"
                      "Content-Length: " + std::to_string (res.body.size()) + "\r\n"
                      "Cache-Control: no-store\r\n"
                      "Access-Control-Allow-Origin: *\r\n"
                      "Connection: close\r\n\r\n" + res.body;
    writeAll (client, out);
}
