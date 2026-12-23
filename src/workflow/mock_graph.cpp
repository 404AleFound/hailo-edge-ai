#include "workflow/mock_graph.hpp"

#include <stdexcept>
#include <utility>
#include <variant>

namespace vvision {
namespace {

TaskList
tasksAfter(const MockGraph& graph, std::uint64_t first_seed, std::optional<std::size_t> parent)
{
    TaskList tasks;
    for (std::size_t i = 0; i < graph.tasks.size(); ++i) {
        const auto& stage = graph.tasks[i];
        if (stage.after != parent)
            continue;

        MkParams params{first_seed + i, stage.min_ms, stage.max_ms, stage.fail_rate, i};
        tasks.push_back(Task{stage.device, TaskType::Mock, params});
    }
    return tasks;
}

} // namespace

std::string
MockGraph::taskName(const Task& task) const
{
    return tasks.at(std::get<MkParams>(task.params).stage).name;
}

TaskCallbacksFactory
makeMockCallbacksFactory(std::shared_ptr<const MockGraph> graph)
{
    if (!graph)
        throw std::invalid_argument("Missing mock graph");

    return [graph = std::move(graph)](const Frame& frame) {
        const auto seed = graph->seed + frame.id * graph->tasks.size();
        TaskCallbacks callbacks;
        callbacks.onInitialized = [graph, seed] {
            return tasksAfter(*graph, seed, std::nullopt);
        };
        // 只有成功完成的阶段才派生后继。失败和取消只影响当前分支。
        callbacks.onCompleted = [graph, seed](const Task& task, const Result&) {
            return tasksAfter(*graph, seed, std::get<MkParams>(task.params).stage);
        };
        return callbacks;
    };
}

} // namespace vvision
