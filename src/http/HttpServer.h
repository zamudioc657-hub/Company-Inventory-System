#pragma once

#include <atomic>
#include <string>

#include "HttpTypes.h"

// Tiny blocking HTTP/1.1 server. It only listens on the loopback address, the
// application is a local desktop program, not something that is exposed to the network.
class HttpServer {
public:
    HttpServer(int port, HttpHandler handler);
    ~HttpServer();

    // Returns false (and fills error) when the port cannot be opened.
    bool start(std::string& error);
    void run();  // blocks until stop()
    void stop();

    int port() const { return port_; }

private:
    void handleConnection(long long socketHandle);

    int port_;
    HttpHandler handler_;
    std::atomic<bool> running_{false};
    std::atomic<int> active_{0};
    long long listenSocket_ = -1;
};
