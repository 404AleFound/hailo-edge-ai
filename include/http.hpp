#pragma once

#include <atomic>
#include <cstdint>
#include <string>

namespace hailo_edge_ai {

class JpegBuffer;

class HttpServer {
public:
    HttpServer(const std::string& ip, uint16_t port);
    void run(JpegBuffer& buffer, const std::atomic_bool& stop);

private:
    void serveClient(int fd, JpegBuffer& buffer, const std::atomic_bool& stop);
    std::string ip;
    uint16_t port;
};

} // namespace hailo_edge_ai
