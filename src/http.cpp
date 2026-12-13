#include "logging.hpp"
#include "http.hpp"
#include "jpeg.hpp"
#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <system_error>

namespace hailo_edge_ai {

using namespace std::chrono_literals;

HttpServer::HttpServer(const std::string& ip, uint16_t port) : ip(ip), port(port) {}

static bool sendAll(int fd, const void* buf, size_t size) {
    auto ptr = static_cast<const char*>(buf);
    while (size) {
        auto n = send(fd, ptr, size, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                LOG_WARN << "HTTP send timeout";
            }
            return false;
        }
        size -= n;
        ptr += n;
    }
    return true;
}

void HttpServer::serveClient(int fd, JpegBuffer& buffer, const std::atomic_bool& stop) {
    timeval timeout{2, 0};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    std::string req;
    char buf[1024];
    auto end = Clock::now() + 3s;
    while (req.find("\r\n\r\n") == std::string::npos) {
        if (stop || req.size() >= 8192 || Clock::now() > end)
            return;
        auto n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0)
            return;
        req.append(buf, n);
    }
    auto writeText = [fd](const std::string& s) {
        return sendAll(fd, s.data(), s.size());
    };
    if (req.rfind("GET /stream ", 0) != 0 && req.rfind("GET / ", 0) != 0) {
        writeText("HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
        return;
    }
    if (!writeText("HTTP/1.1 200 OK\r\nCache-Control: no-store\r\nConnection: close\r\n"
                   "Content-Type: multipart/x-mixed-replace; boundary=frame\r\n\r\n"))
        return;
    uint64_t seq = 0;
    while (!stop) {
        auto data = buffer.wait(seq);
        if (!data) {
            pollfd f{fd, POLLIN, 0};
            if (poll(&f, 1, 0) > 0)
                return;
            continue;
        }
        if (!writeText("--frame\r\nContent-Type: image/jpeg\r\nContent-Length: " +
                       std::to_string(data->size()) + "\r\n\r\n") ||
            !sendAll(fd, data->data(), data->size()) || !writeText("\r\n"))
            return;
    }
}

struct Socket {
    int fd;

    ~Socket() {
        if (fd >= 0)
            close(fd);
    }
};

void HttpServer::run(JpegBuffer& buffer, const std::atomic_bool& stop) {
    Socket s{socket(AF_INET, SOCK_STREAM, 0)};
    if (s.fd < 0)
        throw std::system_error(errno, std::generic_category(), "socket");
    int one = 1;
    setsockopt(s.fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1)
        throw std::runtime_error("Invalid IPv4");
    if (bind(s.fd, (sockaddr*)&addr, sizeof(addr)) < 0 || listen(s.fd, 2) < 0)
        throw std::system_error(errno, std::generic_category(), "listen on port " + std::to_string(port));
    LOG_INFO << "Preview http://" << ip << ":" << port << "/stream";
    while (!stop) {
        pollfd f{s.fd, POLLIN, 0};
        int rc = poll(&f, 1, 250);
        if (rc == 0 || (rc < 0 && errno == EINTR))
            continue;
        if (rc < 0)
            throw std::system_error(errno, std::generic_category(), "poll");
        Socket client{accept(s.fd, nullptr, nullptr)};
        if (client.fd >= 0) {
            LOG_INFO << "HTTP client connected";
            serveClient(client.fd, buffer, stop);
            LOG_INFO << "HTTP client disconnected";
        }
    }
}

} // namespace hailo_edge_ai
