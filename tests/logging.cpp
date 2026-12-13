#include "logging.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <regex>
#include <set>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace hailo_edge_ai::logging;
namespace fs = std::filesystem;

static void require(bool ok, const char* reason) {
    if (!ok)
        throw std::runtime_error(reason);
}

static std::string readFile(const fs::path& path) {
    std::ifstream in(path);
    require(in.is_open(), "cannot read test output");
    return {std::istreambuf_iterator<char>(in), {}};
}

static void testLevels(const fs::path& dir) {
    auto& logger = Logger::instance();
    require(logger.level() == LogLevel::Info, "default level");
    require(logger.setFile(dir / "levels"), "open levels file");
    int evaluated = 0;
    LOG_DEBUG << ++evaluated;
    const int line = __LINE__ + 1;
    LOG_INFO << "stream " << 42 << std::endl;
    logger.setLevel(LogLevel::Warn);
    if (true)
        LOG_INFO << ++evaluated;
    else
        ++evaluated;
    logger.write(LogLevel::Info, "filtered");
    LOG_WARN << "warning";
    LOG_ERROR << "failure";
    logger.setLevel(LogLevel::Off);
    LOG_ERROR << ++evaluated;
    require(!logger.enabled(LogLevel::Off) && evaluated == 0, "filter or lazy evaluation");
    logger.setLevel(LogLevel::Debug);
    LOG_DEBUG << "debug";
    require(logger.flush(), "flush");

    const auto text = readFile(dir / "levels");
    const std::regex prefix(
        R"(^\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{3} \[INFO\] \[[0-9]+\] logging\.cpp:)" +
        std::to_string(line) + " testLevels stream 42\n");
    require(std::regex_search(text, prefix), "timestamp, thread, file, line or function");
    require(std::count(text.begin(), text.end(), '\n') == 4, "unexpected record count");
    for (const auto* label : {"[DEBUG]", "[INFO]", "[WARN]", "[ERROR]"})
        require(text.find(label) != std::string::npos, "missing severity");
    require(text == readFile(dir / "console"), "stderr and file differ");
}

static void testOutputs(const fs::path& dir) {
    auto& logger = Logger::instance();
    require(!logger.setFile(dir / "missing" / "log"), "invalid path accepted");
    LOG_INFO << "previous file";
    require(logger.setFile(""), "disable file");
    LOG_WARN << "console only";
    require(logger.flush(), "console flush");
    const auto text = readFile(dir / "levels");
    require(text.find("previous file") != std::string::npos, "old file lost");
    require(text.find("console only") == std::string::npos, "file still active");
    require(readFile(dir / "console").find("console only") != std::string::npos,
            "stderr fallback");
    require(logger.setFile(dir / "levels"), "reopen log");
    LOG_INFO << "append";
    require(logger.flush() && readFile(dir / "levels").find(text) == 0, "file truncated");
    if (fs::exists("/dev/full")) {
        require(logger.setFile("/dev/full"), "open full device");
        LOG_ERROR << "disk full";
        require(!logger.flush(), "write failure not reported");
        logger.setFile("");
        require(readFile(dir / "console").find("disk full") != std::string::npos, "lost error");
    }
}

static void testConcurrent(const fs::path& dir) {
    auto& logger = Logger::instance();
    require(logger.setFile(dir / "parallel"), "open parallel file");
    std::set<std::string> pending;
    std::vector<std::thread> workers;
    std::atomic<bool> same{true};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 1000; ++j)
            pending.insert(std::to_string(i) + "/" + std::to_string(j));
        workers.emplace_back([&, i] {
            if (&Logger::instance() != &logger)
                same = false;
            for (int j = 0; j < 1000; ++j)
                LOG_INFO << "record=" << i << '/' << j;
        });
    }
    for (auto& worker : workers)
        worker.join();
    require(same && logger.flush(), "singleton or flush");
    std::ifstream in(dir / "parallel");
    std::string line;
    while (std::getline(in, line)) {
        auto start = line.find("record=");
        require(start != std::string::npos && pending.erase(line.substr(start + 7)) == 1,
                "duplicate or broken record");
    }
    require(pending.empty(), "missing records");
}

int main() {
    char temp[] = "/tmp/pi-logging-XXXXXX";
    if (!mkdtemp(temp))
        return 1;
    const fs::path dir(temp);
    int status = 0;
    try {
        require(std::freopen((dir / "console").c_str(), "w", stderr), "capture stderr");
        testLevels(dir);
        testOutputs(dir);
        testConcurrent(dir);
        std::cout << "Verified level filtering, lazy evaluation, output and 4000 records\n";
    } catch (const std::exception& error) {
        std::cout << error.what() << '\n';
        status = 1;
    }
    Logger::instance().setFile("");
    fs::remove_all(dir);
    return status;
}
