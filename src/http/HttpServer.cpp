#include "HttpServer.h"

#include <cstring>
#include <iostream>
#include <thread>

#include "../core/Util.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
static const SocketHandle kInvalidSocket = INVALID_SOCKET;
static void closeSocket(SocketHandle s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using SocketHandle = int;
static const SocketHandle kInvalidSocket = -1;
static void closeSocket(SocketHandle s) { ::close(s); }
#endif

namespace {

const size_t kMaxHeaderBytes = 32 * 1024;
const size_t kMaxBodyBytes = 6 * 1024 * 1024;
const int kMaxConnections = 64;

const char* reasonPhrase(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Payload Too Large";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "OK";
    }
}

bool sendAll(SocketHandle s, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
#ifdef _WIN32
        int n = ::send(s, data.data() + sent, static_cast<int>(data.size() - sent), 0);
#else
        ssize_t n = ::send(s, data.data() + sent, data.size() - sent, 0);
#endif
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

void sendResponse(SocketHandle s, const HttpResponse& res) {
    std::string out = "HTTP/1.1 " + std::to_string(res.status) + " " + reasonPhrase(res.status) + "\r\n";
    out += "Content-Type: " + res.contentType + "\r\n";
    out += "Content-Length: " + std::to_string(res.body.size()) + "\r\n";
    out += "Connection: close\r\n";
    out += "X-Content-Type-Options: nosniff\r\n";
    out += "X-Frame-Options: DENY\r\n";
    out += "Referrer-Policy: no-referrer\r\n";
    out += "Content-Security-Policy: default-src 'self'; img-src 'self' data:; style-src 'self' 'unsafe-inline'; "
           "frame-ancestors 'none'\r\n";
    for (const auto& h : res.headers) out += h.first + ": " + h.second + "\r\n";
    out += "\r\n";
    sendAll(s, out);
    if (!res.body.empty()) sendAll(s, res.body);
}

void sendSimple(SocketHandle s, int status, const std::string& message) {
    HttpResponse r;
    r.error(status, message);
    sendResponse(s, r);
}

}  // namespace

HttpServer::HttpServer(int port, HttpHandler handler) : port_(port), handler_(std::move(handler)) {}

HttpServer::~HttpServer() { stop(); }

bool HttpServer::start(std::string& error) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        error = "Could not start Winsock.";
        return false;
    }
#endif
    SocketHandle s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s == kInvalidSocket) {
        error = "Could not create a socket.";
        return false;
    }

#ifndef _WIN32
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof yes);
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port_));
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        closeSocket(s);
        error = "Port " + std::to_string(port_) +
                " is already in use. Close the other copy of the program or change the port in config/database.ini.";
        return false;
    }
    if (::listen(s, 32) != 0) {
        closeSocket(s);
        error = "Could not listen on port " + std::to_string(port_) + ".";
        return false;
    }
    listenSocket_ = static_cast<long long>(s);
    running_ = true;
    return true;
}

void HttpServer::run() {
    while (running_) {
        sockaddr_in peer{};
#ifdef _WIN32
        int len = sizeof peer;
#else
        socklen_t len = sizeof peer;
#endif
        SocketHandle c = ::accept(static_cast<SocketHandle>(listenSocket_), reinterpret_cast<sockaddr*>(&peer), &len);
        if (c == kInvalidSocket) {
            if (!running_) break;
            continue;
        }
        if (active_ >= kMaxConnections) {
            sendSimple(c, 503, "Server is busy.");
            closeSocket(c);
            continue;
        }
        ++active_;
        std::thread([this, c]() {
            handleConnection(static_cast<long long>(c));
            --active_;
        }).detach();
    }
}

void HttpServer::stop() {
    if (!running_.exchange(false)) return;
    closeSocket(static_cast<SocketHandle>(listenSocket_));
}

void HttpServer::handleConnection(long long handle) {
    SocketHandle s = static_cast<SocketHandle>(handle);

#ifdef _WIN32
    DWORD timeoutMs = 20000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof timeoutMs);
#else
    timeval tv{};
    tv.tv_sec = 20;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof tv);
#endif

    std::string buffer;
    char chunk[8192];
    size_t headerEnd = std::string::npos;

    while (headerEnd == std::string::npos) {
        int n = static_cast<int>(::recv(s, chunk, sizeof chunk, 0));
        if (n <= 0) { closeSocket(s); return; }
        buffer.append(chunk, static_cast<size_t>(n));
        headerEnd = buffer.find("\r\n\r\n");
        if (headerEnd == std::string::npos && buffer.size() > kMaxHeaderBytes) {
            sendSimple(s, 400, "Request headers are too large.");
            closeSocket(s);
            return;
        }
    }

    HttpRequest req;
    std::string head = buffer.substr(0, headerEnd);
    std::string rest = buffer.substr(headerEnd + 4);

    size_t lineEnd = head.find("\r\n");
    std::string requestLine = head.substr(0, lineEnd);
    size_t sp1 = requestLine.find(' ');
    size_t sp2 = requestLine.rfind(' ');
    if (sp1 == std::string::npos || sp2 == sp1) {
        sendSimple(s, 400, "Bad request.");
        closeSocket(s);
        return;
    }
    req.method = requestLine.substr(0, sp1);
    std::string target = requestLine.substr(sp1 + 1, sp2 - sp1 - 1);
    size_t qm = target.find('?');
    req.path = util::urlDecode(qm == std::string::npos ? target : target.substr(0, qm));
    req.query = qm == std::string::npos ? "" : target.substr(qm + 1);

    if (lineEnd != std::string::npos) {
        for (const auto& line : util::split(head.substr(lineEnd + 2), '\n')) {
            std::string l = util::trim(line);
            size_t colon = l.find(':');
            if (colon == std::string::npos) continue;
            req.headers[util::toLower(util::trim(l.substr(0, colon)))] = util::trim(l.substr(colon + 1));
        }
    }

    auto cookie = req.headers.find("cookie");
    if (cookie != req.headers.end()) {
        for (const auto& part : util::split(cookie->second, ';')) {
            std::string p = util::trim(part);
            size_t eq = p.find('=');
            if (eq != std::string::npos) req.cookies[p.substr(0, eq)] = p.substr(eq + 1);
        }
    }

    long long contentLength = util::parseInt(req.header("content-length"), 0);
    if (contentLength < 0 || static_cast<size_t>(contentLength) > kMaxBodyBytes) {
        sendSimple(s, 413, "The request is too large.");
        closeSocket(s);
        return;
    }
    if (contentLength > 0 && util::toLower(req.header("expect")) == "100-continue" && rest.empty())
        sendAll(s, "HTTP/1.1 100 Continue\r\n\r\n");

    while (static_cast<long long>(rest.size()) < contentLength) {
        int n = static_cast<int>(::recv(s, chunk, sizeof chunk, 0));
        if (n <= 0) { closeSocket(s); return; }
        rest.append(chunk, static_cast<size_t>(n));
    }
    req.body = rest.substr(0, static_cast<size_t>(contentLength));

    HttpResponse res;
    try {
        handler_(req, res);
    } catch (const std::exception& e) {
        std::cerr << "[error] unhandled: " << e.what() << std::endl;
        res = HttpResponse();
        res.error(500, "Something went wrong on our side.");
    }
    sendResponse(s, res);
    closeSocket(s);
}
