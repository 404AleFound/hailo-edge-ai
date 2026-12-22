#include "vision/executor_cpu.hpp"
#include "vision/executor_npu.hpp"

#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace vvision;

namespace {

void check(bool ok)
{
    if (!ok)
        throw std::logic_error("Executor test failed");
}

struct Stats {
    int loaded{};
    int released{};
    int calls{};
    bool backend_released{};
    bool released_in_order{};
};

struct Model final : IInferenceModel {
    Model(Stats& stats, int id) : stats_(stats), id_(id) {}
    ~Model() override { ++stats_.released; }

    cv::Size inputSize() const override { return {8, 8}; }
    OutputMap infer(const cv::Mat& input) override
    {
        check(!stats_.backend_released && input.size() == inputSize());
        ++stats_.calls;
        return {{"id", cv::Mat(1, 1, CV_32S, cv::Scalar(id_))}};
    }

    Stats& stats_;
    int id_;
};

struct Backend final : IInferenceBackend {
    explicit Backend(Stats& stats) : stats_(stats) {}
    ~Backend() override
    {
        stats_.released_in_order = stats_.released == stats_.loaded;
        stats_.backend_released = true;
    }

    TaskDevice device() const noexcept override { return TaskDevice::NPU; }
    ModelPtr loadModel(const std::string& path) override
    {
        ++stats_.loaded;
        return std::make_unique<Model>(stats_, path == "detector" ? 1 : 2);
    }

    Stats& stats_;
};

struct Algorithm final : IAlgorithm {
    Algorithm(TaskType type, IInferenceBackend::ModelPtr model)
        : type_(type), model_(std::move(model)) {}

    TaskType taskType() const override { return type_; }
    TaskOutput run(const Frame& frame, const TaskParams&) override
    {
        const int id = model_->infer(frame.image).at("id").at<int>(0);
        if (type_ == TaskType::VehicleDetection) {
            check(id == 1);
            return VdOutput{};
        }
        check(id == 2);
        return VcOutput{};
    }

    TaskType type_;
    IInferenceBackend::ModelPtr model_;
};

struct Graph final : TaskGraph {
    TaskList onInitialize(const Frame&) const override
    {
        return {{TaskDevice::NPU, TaskType::VehicleDetection, VdParams{}},
                {TaskDevice::NPU, TaskType::PlateOcr, PoParams{}},
                {TaskDevice::NPU, TaskType::VehicleClassification, VcParams{}},
                {TaskDevice::NPU, TaskType::VehicleDetection, VdParams{}}};
    }
    TaskList onCompleted(const Frame&, const Task&, const Result&) const override { return {}; }
};

NPUExecutor::Config makeConfig(Stats& stats)
{
    NPUExecutor::Config config;
    config.backend = std::make_unique<Backend>(stats);
    config.algorithms.push_back(std::make_unique<Algorithm>(
        TaskType::VehicleDetection, config.backend->loadModel("detector")));
    config.algorithms.push_back(std::make_unique<Algorithm>(
        TaskType::VehicleClassification, config.backend->loadModel("classifier")));
    return config;
}

void testDispatch()
{
    Frame frame;
    frame.image = cv::Mat::zeros(8, 8, CV_8UC3);
    auto ctx = std::make_shared<Context>(std::move(frame), std::make_unique<Graph>());
    BQueue<WorkItem> queue(4);
    for (auto id : ctx->initTask())
        check(queue.tryPush({id, ctx}));
    queue.close();

    Stats stats;
    std::vector<Result> results;
    {
        NPUExecutor executor(queue, [&](const WorkItem& item, Result result) {
            check(item.taskid == results.size());
            results.push_back(std::move(result));
        }, makeConfig(stats));
        check(executor.device() == TaskDevice::NPU);
        check(executor.hasAlgorithm(TaskType::VehicleDetection));
        check(!executor.hasAlgorithm(TaskType::PlateOcr) && !executor.hasAlgorithm(TaskType::Mock));
        executor.run();
        check(stats.loaded == 2 && stats.calls == 3 && stats.released == 0);
    }
    check(stats.backend_released && stats.released_in_order);
    check(results.size() == 4 && !results[1].success() && results[1].error);
    check(std::holds_alternative<VdOutput>(results[0].output));
    check(std::holds_alternative<VcOutput>(results[2].output));
    check(std::holds_alternative<VdOutput>(results[3].output));
}

void testInvalidConfig()
{
    BQueue<WorkItem> queue(1);
    auto finish = [](const WorkItem&, Result) {};
    Stats wrong;
    try {
        CPUExecutor executor(queue, finish, makeConfig(wrong));
        check(false);
    } catch (const std::invalid_argument&) {}
    check(wrong.backend_released && wrong.released_in_order);

    // 注册到一半抛异常，剩余模型也必须先于后端释放。
    for (bool duplicate : {true, false}) {
        Stats stats;
        auto config = makeConfig(stats);
        if (duplicate)
            config.algorithms.push_back(std::make_unique<Algorithm>(
                TaskType::VehicleDetection, config.backend->loadModel("detector")));
        else
            config.algorithms.push_back(nullptr);
        config.algorithms.push_back(std::make_unique<Algorithm>(
            TaskType::PlateDetection, config.backend->loadModel("plate")));
        try {
            NPUExecutor executor(queue, finish, std::move(config));
            check(false);
        } catch (const std::invalid_argument&) {}
        check(stats.backend_released && stats.released_in_order);
    }
}

} // namespace

int main()
{
    testDispatch();
    testInvalidConfig();
}
