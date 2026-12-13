// Real-socket smoke tests for RemoteServer.
#include "RemoteServer.h"

#include <cstdio>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static std::string request (int port, const std::string& raw)
{
    juce::StreamingSocket s;
    if (! s.connect ("127.0.0.1", port, 2000)) return "CONNECT_FAILED";
    s.write (raw.data(), (int) raw.size());
    std::string out;
    char buf[4096];
    while (s.waitUntilReady (true, 2000) > 0)
    {
        const int n = s.read (buf, sizeof (buf), false);
        if (n <= 0) break;
        out.append (buf, (size_t) n);
    }
    return out;
}

static std::string get (int port, const std::string& path)
{
    return request (port, "GET " + path + " HTTP/1.1\r\nHost: x\r\n\r\n");
}

static bool contains (const std::string& s, const std::string& sub) { return s.find (sub) != std::string::npos; }

int main()
{
    CHECK (RemoteServer::parseRequestPath ("GET /state?x=1 HTTP/1.1\r\n") == "/state");
    CHECK (RemoteServer::parseRequestPath ("GET / HTTP/1.1") == "/");
    CHECK (RemoteServer::parseRequestPath ("POST / HTTP/1.1\r\n").empty());
    CHECK (RemoteServer::parseRequestPath ("GET nope HTTP/1.1\r\n").empty());
    CHECK (RemoteServer::parseRequestPath ("GET /x").empty());

    auto handler = [] (const std::string& path)
    {
        RemoteServer::Response r;
        if (path == "/hello") { r.body = "world"; }
        else { r.status = 404; r.body = "Not found"; }
        return r;
    };

    RemoteServer a (handler), b (handler);
    CHECK (a.start (18765));
    CHECK (b.start (18765));
    CHECK (a.isListening() && b.isListening() && a.getPort() != b.getPort());

    const auto ok = get (a.getPort(), "/hello?cache=1");
    CHECK (contains (ok, "HTTP/1.1 200 OK"));
    CHECK (contains (ok, "Content-Length: 5"));
    CHECK (contains (ok, "\r\n\r\nworld"));

    CHECK (contains (get (b.getPort(), "/missing"), "HTTP/1.1 404"));
    CHECK (contains (request (a.getPort(), "POST /hello HTTP/1.1\r\n\r\n"), "HTTP/1.1 405"));
    CHECK (contains (request (a.getPort(), "GET bad HTTP/1.1\r\n\r\n"), "HTTP/1.1 400"));

    for (int i = 0; i < 20; ++i)
        CHECK (contains (get (a.getPort(), "/hello"), "world"));

    const int port = a.getPort();
    a.stop();
    CHECK (! a.isListening());
    CHECK (get (port, "/hello") == "CONNECT_FAILED");
    CHECK (a.start (port, 1));  // port is reusable after stop
    a.stop();
    b.stop();

    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
