#include "http.hpp"
#include "jpeg.hpp"

#include <arpa/inet.h>
#include <chrono>
#include <csignal>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <unistd.h>

using namespace hailo_edge_ai;
using namespace std::chrono_literals;

struct Socket {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    ~Socket() { close(fd); }
};

static void checkResponse(const sockaddr_in& address, std::string path, std::string expected) {
    for (int attempt = 0; attempt < 100; ++attempt) {
        Socket client;
        if (connect(client.fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) < 0) {
            std::this_thread::sleep_for(10ms);
            continue;
        }
        timeval timeout{2, 0};
        setsockopt(client.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        const auto request = "GET " + path + " HTTP/1.0\r\n\r\n";
        if (send(client.fd, request.data(), request.size(), 0) != ssize_t(request.size()))
            throw std::runtime_error("request failed");
        std::string response;
        char data[512];
        while (response.size() < 4096) {
            auto count = recv(client.fd, data, sizeof(data), 0);
            if (count <= 0)
                break;
            response.append(data, count);
            if (response.find(expected) != std::string::npos)
                return;
        }
        throw std::runtime_error("unexpected response for " + path);
    }
    throw std::runtime_error("server did not start");
}

int main() {
    std::signal(SIGPIPE, SIG_IGN);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    {
        Socket probe;
        socklen_t length = sizeof(address);
        auto* addr = reinterpret_cast<sockaddr*>(&address);
        if (bind(probe.fd, addr, length) || getsockname(probe.fd, addr, &length))
            return 1;
    }
    HttpServer server("127.0.0.1", ntohs(address.sin_port));
    JpegBuffer buffer;
    buffer.publish({'a', 'b', 'c'});
    std::atomic_bool stop{false};
    std::thread worker([&] { server.run(buffer, stop); });
    int status = 0;
    try {
        checkResponse(address, "/missing", "404 Not Found");
        checkResponse(address, "/stream", "Content-Length: 3\r\n\r\nabc\r\n");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    stop = true;
    worker.join();
    return status;
}
