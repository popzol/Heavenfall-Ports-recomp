// A small HTTP/1.1 server on 127.0.0.1 for the PC's host tests (Windows' sockets, one connection at a time, each closed
// after its answer): what GitHub's API and release downloads answer, with ranges, redirects, errors and connections cut
// on purpose. Routes are exact paths; a request for another path is a 404. Header-only.
#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct TestRoute {
    std::string body;
    int status = 200;              // the answer once the errors below are used up
    std::vector<int> errors;       // statuses answered first, one per request (500, 404...)
    std::string location;          // a redirect: 302 to here
    bool ranges = true;            // a Range is answered with 206 (else the whole body, 200)
    std::vector<size_t> cuts;      // body bytes after which a request's connection is cut, one per request
    bool no_length = false;        // no Content-Length (the body ends with the connection)
    int requests = 0;              // (counted)
    std::vector<long long> range_asked;  // each request's Range start (-1: none)
};

class TestServer {
public:
    TestServer() {
        WSADATA w;
        WSAStartup(MAKEWORD(2, 2), &w);
        listener_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = 0;
        bind(listener_, reinterpret_cast<sockaddr*>(&a), sizeof a);
        int len = sizeof a;
        getsockname(listener_, reinterpret_cast<sockaddr*>(&a), &len);
        port_ = ntohs(a.sin_port);
        listen(listener_, 16);
        thread_ = std::thread([this] { Serve(); });
    }
    ~TestServer() {
        stop_ = true;
        closesocket(listener_);
        if (thread_.joinable()) thread_.join();
        WSACleanup();
    }
    std::string base() const { return "http://127.0.0.1:" + std::to_string(port_); }
    TestRoute& route(const std::string& path) {
        std::lock_guard<std::mutex> lock(mutex_);
        return routes_[path];
    }
    TestRoute snapshot(const std::string& path) {
        std::lock_guard<std::mutex> lock(mutex_);
        return routes_[path];
    }
    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        routes_.clear();
    }

private:
    void Serve() {
        while (!stop_) {
            SOCKET c = accept(listener_, nullptr, nullptr);
            if (c == INVALID_SOCKET) {
                if (stop_) return;
                continue;
            }
            if (!Answer(c)) shutdown(c, SD_BOTH);  // (a cut one is reset, not closed)
            closesocket(c);
        }
    }
    static void SendAll(SOCKET c, const char* p, size_t n) {
        while (n > 0) {
            const int k = send(c, p, static_cast<int>(n > 65536 ? 65536 : n), 0);
            if (k <= 0) return;
            p += k, n -= static_cast<size_t>(k);
        }
    }
    // True when the connection was cut on purpose
    bool Answer(SOCKET c) {
        std::string req;
        char buf[4096];
        while (req.find("\r\n\r\n") == std::string::npos && req.size() < 65536) {
            const int k = recv(c, buf, sizeof buf, 0);
            if (k <= 0) return false;
            req.append(buf, static_cast<size_t>(k));
        }
        const size_t sp1 = req.find(' '), sp2 = req.find(' ', sp1 + 1);
        if (sp1 == std::string::npos || sp2 == std::string::npos) return false;
        const std::string path = req.substr(sp1 + 1, sp2 - sp1 - 1);
        long long from = -1;
        for (const char* key : {"\r\nRange: bytes=", "\r\nrange: bytes="}) {
            const size_t r = req.find(key);
            if (r != std::string::npos) from = std::atoll(req.c_str() + r + std::strlen(key));
        }
        TestRoute route;
        size_t cut = static_cast<size_t>(-1);
        int status = 404;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = routes_.find(path);
            if (it != routes_.end()) {
                TestRoute& r = it->second;
                const int n = r.requests++;
                r.range_asked.push_back(from);
                route = r;
                status = n < static_cast<int>(r.errors.size()) ? r.errors[static_cast<size_t>(n)]
                         : !r.location.empty()                 ? 302
                                                                : r.status;
                if (n < static_cast<int>(r.cuts.size())) cut = r.cuts[static_cast<size_t>(n)];
            }
        }
        std::string head, body;
        if (status == 302) {
            head = "HTTP/1.1 302 Found\r\nLocation: " + route.location + "\r\nContent-Length: 0\r\n";
        } else if (status != 200) {
            body = "{\"message\": \"error\"}";
            head = "HTTP/1.1 " + std::to_string(status) + " Error\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
        } else if (from > 0 && route.ranges) {
            if (static_cast<size_t>(from) >= route.body.size()) {
                head = "HTTP/1.1 416 Range Not Satisfiable\r\nContent-Length: 0\r\n";
            } else {
                body = route.body.substr(static_cast<size_t>(from));
                head = "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes " + std::to_string(from) + "-" +
                       std::to_string(route.body.size() - 1) + "/" + std::to_string(route.body.size()) +
                       "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
            }
        } else {
            body = route.body;
            head = "HTTP/1.1 200 OK\r\n";
            if (!route.no_length) head += "Content-Length: " + std::to_string(body.size()) + "\r\n";
        }
        head += "Connection: close\r\n\r\n";
        SendAll(c, head.data(), head.size());
        if (cut < body.size()) {
            SendAll(c, body.data(), cut);
            // (the connection ends before the body does, as a dropped network leaves a download: ended from this
            // side and the client's own end waited for, so that the bytes sent reach it whatever its load; a reset
            // straight away throws away what the client had not read yet, and the test then depended on timing)
            shutdown(c, SD_SEND);
            DWORD wait_ms = 5000;
            setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&wait_ms), sizeof wait_ms);
            char sink[256];
            while (recv(c, sink, sizeof sink, 0) > 0) {
            }
            linger l{1, 0};
            setsockopt(c, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&l), sizeof l);
            return true;
        }
        SendAll(c, body.data(), body.size());
        return false;
    }

    SOCKET listener_ = INVALID_SOCKET;
    int port_ = 0;
    std::atomic<bool> stop_{false};
    std::thread thread_;
    std::mutex mutex_;
    std::map<std::string, TestRoute> routes_;
};
