#include "workflow/scheduler_fifo.hpp"
#include "framework/context.hpp"

namespace vvision {

std::optional<WorkItem>
fifoPolicy(const ActiveContexts& contexts, TaskDevice device)
{
    for (const auto& ctx : contexts) {
        const auto count = ctx->amount();
        for (TaskId id = 0; id < count; ++id) {
            if (ctx->getState(id) == TaskState::Pending && ctx->getTask(id).device == device)
                return WorkItem{id, ctx};
        }
    }
    return std::nullopt;
}

} // namespace vvision
