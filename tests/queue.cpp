#include "queue.h"

#include <chrono>
#include <cstdlib>
#include <future>
#include <iostream>
#include <stdexcept>
#include <utility>

using hailo_edge_ai::BoundedQueue;
using namespace std::chrono_literals;

static void require(bool ok, const char* reason) {
    if (!ok)
        throw std::runtime_error(reason);
}

template <class T>
static T getWithin(std::future<T>& result, const char* reason) {
    if (result.wait_for(2s) != std::future_status::ready) {
        std::cerr << reason << '\n';
        std::exit(EXIT_FAILURE);
    }
    return result.get();
}

template <class Operation>
static auto startOperation(Operation operation) {
    std::promise<void> entered;
    auto started = entered.get_future();
    auto result = std::async(std::launch::async,
        [entered = std::move(entered), operation = std::move(operation)]() mutable {
            entered.set_value();
            return operation();
        });
    getWithin(started, "queue worker did not start");
    return result;
}

static void testInvalidCapacity() {
    try {
        BoundedQueue<int> queue(0);
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("queue accepted capacity zero");
}

static void testFifoAndClose() {
    BoundedQueue<int> queue(2);
    require(queue.push(10) && queue.push(20), "open queue rejected a value");
    queue.close();
    require(!queue.push(30), "closed queue accepted a value");
    require(queue.pop() == 10, "queue lost the first value on close");
    require(queue.pop() == 20, "queue lost the second value on close");
    require(!queue.pop(), "drained queue returned a value");
}

static void testDropOldest() {
    BoundedQueue<int> queue(2);
    require(queue.push(10) && queue.push(20) && queue.push(30), "queue rejected a value on overflow");
    queue.close();
    require(queue.pop() == 20, "overflow did not discard the oldest value");
    require(queue.pop() == 30, "overflow lost the newest value");
    require(!queue.pop(), "queue exceeded its capacity");
}

static void testPushWaitsForSpace() {
    BoundedQueue<int> queue(1, true);
    require(queue.push(10), "could not fill blocking queue");

    auto writer = startOperation([&] { return queue.push(20); });
    const auto beforePop = writer.wait_for(50ms);
    const auto first = queue.pop();
    const bool written = getWithin(writer, "pop did not wake the blocked writer");
    queue.close();

    require(beforePop == std::future_status::timeout, "push completed while queue was full");
    require(first == 10, "blocking queue did not preserve the queued value");
    require(written && queue.pop() == 20, "writer did not enqueue its value after pop");
}

static void testPushWakesReader() {
    BoundedQueue<int> queue(1, true);
    auto reader = startOperation([&] { return queue.pop(); });
    const auto beforePush = reader.wait_for(50ms);
    const bool written = queue.push(10);
    const auto value = getWithin(reader, "push did not wake the blocked reader");

    require(beforePush == std::future_status::timeout, "pop completed while queue was empty and open");
    require(written && value == 10, "reader did not receive the queued value");
}

static void testCloseWakesReader() {
    BoundedQueue<int> queue(1, true);
    auto reader = startOperation([&] { return queue.pop(); });
    const auto beforeClose = reader.wait_for(50ms);
    queue.close();

    const auto value = getWithin(reader, "close did not wake the blocked reader");
    require(beforeClose == std::future_status::timeout, "reader did not wait on the empty queue");
    require(!value, "reader received a value from an empty closed queue");
}

static void testCloseWakesWriter() {
    BoundedQueue<int> queue(1, true);
    require(queue.push(10), "could not fill queue before closing");
    auto writer = startOperation([&] { return queue.push(20); });
    const auto beforeClose = writer.wait_for(50ms);
    queue.close();

    const bool written = getWithin(writer, "close did not wake the blocked writer");
    require(beforeClose == std::future_status::timeout, "writer did not wait on the full queue");
    require(!written, "waiting writer inserted a value after close");
    require(queue.pop() == 10 && !queue.pop(), "close did not preserve only the original value");
}

int main() {
    try {
        testInvalidCapacity();
        testFifoAndClose();
        testDropOldest();
        testPushWaitsForSpace();
        testPushWakesReader();
        testCloseWakesReader();
        testCloseWakesWriter();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
