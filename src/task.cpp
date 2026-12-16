#include "core/task.hpp"
#include <algorithm>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace vvision {
namespace {
using Graph = std::unordered_map<TaskId, Task>;

// 调用者持有图锁。迭代遍历后继，菱形依赖中的汇合节点只访问一次。
std::vector<TaskId> 
descendants(const Graph& tasks, TaskId root)
{
    std::vector<TaskId> ids{root};
    std::unordered_set<TaskId> seen{root};
    for (std::size_t i = 0; i < ids.size(); ++i) {
        for (auto next : tasks.at(ids[i]).successors) {
            if (seen.insert(next).second) ids.push_back(next);
        }
    }
    return ids;
}

bool 
terminal(TaskState s)
{
    return s == TaskState::Completed || s == TaskState::Failed ||
           s == TaskState::Cancelled;
}

// 先收集受影响节点，再统一更新状态和计数。
std::size_t 
terminateBranch(Graph& tasks, TaskId id, TaskState state,
                            const std::string& reason)
{
    auto& root = tasks.at(id);
    if (terminal(root.state)) return 0;
    auto ids = descendants(tasks, id);
    root.error_message = reason;
    std::size_t count = 0;
    for (auto current : ids) {
        auto& task = tasks.at(current);
        if (terminal(task.state)) continue;
        task.state = current == id ? state : TaskState::Cancelled;
        ++count;
    }
    return count;
}
} // namespace


void 
TaskGraph::addTask(Task task)
{
    // 加锁，防止多个线程同时修改任务图
    std::lock_guard<std::mutex> lock(mutex_);

    // 检查任务图是否已经封闭
    if (sealed_) 
        throw std::logic_error("Graph is sealed");

    // 检查任务是否为全新的任务
    if (task.state != TaskState::Pending 
        || task.remaining_dependencies 
        || !task.dependencies.empty() 
        || !task.successors.empty() 
        || !task.error_message.empty())
        throw std::invalid_argument("Expected a fresh task");

    // 将任务插入哈希表，如果任务编号重复，则抛出异常
    if (!tasks_.try_emplace(task.id, std::move(task)).second)
        throw std::invalid_argument("Duplicate task ID");
}


void 
TaskGraph::addDependency(TaskId predecessor, TaskId successor)
{
    // 加锁，并发保护
    std::lock_guard<std::mutex> lock(mutex_);

    if (sealed_) throw std::logic_error("Graph is sealed");

    auto& from = tasks_.at(predecessor);
    auto& to = tasks_.at(successor);

    if (to.state != TaskState::Pending)
        throw std::logic_error("Successor already released");

    if (std::find(to.dependencies.begin(), to.dependencies.end(), predecessor)
        != to.dependencies.end()) throw std::invalid_argument("Duplicate edge");

    // 若后继已能到达前驱，加入这条边就会形成环。
    auto reachable = descendants(tasks_, successor);

    if (std::find(reachable.begin(), reachable.end(), predecessor) != reachable.end())
        throw std::invalid_argument("Cycle detected");

    if (from.state == TaskState::Failed || from.state == TaskState::Cancelled)
        throw std::logic_error("Dependency cannot succeed");

    from.successors.push_back(successor);

    try {
        to.dependencies.push_back(predecessor);
    } catch (...) {
        from.successors.pop_back();
        throw;
    }

    // 动态扩图时，已完成的前驱无需再次等待。
    if (from.state != TaskState::Completed) ++to.remaining_dependencies;
}

std::optional<Task> 
TaskGraph::getTask(TaskId id) const
{
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = tasks_.find(id);

    if (it == tasks_.end()) return std::nullopt;
    
    return it->second;
}

std::vector<TaskId> 
TaskGraph::collectReadyTasks()
{
    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<TaskId> ready;
    for (const auto& [id, task] : tasks_) {
        if (task.state == TaskState::Pending && !task.remaining_dependencies)
            ready.push_back(id);
    }

    for (auto id : ready) tasks_.at(id).state = TaskState::Ready;

    return ready;
}

bool 
TaskGraph::markRunning(TaskId id)
{
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = tasks_.find(id);

    if (it == tasks_.end() || it->second.state != TaskState::Ready) return false;

    it->second.state = TaskState::Running;

    return true;
}

std::vector<TaskId> 
TaskGraph::markCompleted(TaskId id)
{
    std::lock_guard<std::mutex> lock(mutex_);

    auto& task = tasks_.at(id);

    // 重复回调和取消后到达的回调不再扣减入度。
    if (task.state != TaskState::Running) return {};

    std::vector<TaskId> ready;

    ready.reserve(task.successors.size());

    task.state = TaskState::Completed;

    ++finished_count_;

    for (auto next : task.successors) {
        auto& child = tasks_.at(next);
        if (child.state != TaskState::Pending) continue;
        if (--child.remaining_dependencies == 0) {
            child.state = TaskState::Ready;
            ready.push_back(next);
        }
    }

    return ready;
}

void 
TaskGraph::markFailed(TaskId id, const std::string& reason)
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (tasks_.at(id).state == TaskState::Running)
        finished_count_ += terminateBranch(tasks_, id, TaskState::Failed, reason);
}

void 
TaskGraph::cancelTask(TaskId id)
{
    std::lock_guard<std::mutex> lock(mutex_);

    finished_count_ += terminateBranch(tasks_, id, TaskState::Cancelled, {});
}

void 
TaskGraph::seal()
{
    std::lock_guard<std::mutex> lock(mutex_);

    sealed_ = true;
}

bool 
TaskGraph::isFinished() const
{
    std::lock_guard<std::mutex> lock(mutex_);

    return sealed_ && finished_count_ == tasks_.size();
}

std::size_t 
TaskGraph::size() const
{
    std::lock_guard<std::mutex> lock(mutex_);

    return tasks_.size();
}
} // namespace vvision
