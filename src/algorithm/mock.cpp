#include "algorithm/mock.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <thread>
#include <variant>

namespace vvision {

Result mock(const MkParams& params)
{
    using namespace std::chrono;
    // 先检查无符号上界，避免构造有符号时长或换算为纳秒时溢出。
    constexpr std::uint64_t max_ms = duration_cast<milliseconds>(nanoseconds::max()).count();
    if (params.min_delay_ms > params.max_delay_ms || params.max_delay_ms > max_ms)
        throw std::invalid_argument("Invalid mock delay range");
    if (!std::isfinite(params.f_rate) || params.f_rate < 0 || params.f_rate > 1)
        throw std::invalid_argument("Invalid mock failure rate");

    std::mt19937_64 random(params.seed);
    std::uniform_int_distribution<std::uint64_t> delay(params.min_delay_ms, params.max_delay_ms);
    std::this_thread::sleep_for(milliseconds(delay(random)));
    if (std::bernoulli_distribution(params.f_rate)(random))
        return {EpOutput{}, nullptr};
    return {MkOutput{true}, nullptr};
}

Result
executeMockTask(const Task& task)
{
    if (task.type != TaskType::Mock)
        throw std::invalid_argument("Expected a Mock task");

    return mock(std::get<MkParams>(task.params));
}

} // namespace vvision
