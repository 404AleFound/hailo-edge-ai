#include "algorithm/algorithm.hpp"

#include <stdexcept>

namespace vvision {

Result
Algorithm::execute(const Frame& frame, const Task& task)
{
    if (task.type != taskType())
        throw std::invalid_argument("Task type does not match algorithm");

    return Result{run(frame, task.params), nullptr};
}

} // namespace vvision
