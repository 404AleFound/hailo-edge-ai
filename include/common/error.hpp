#pragma once

#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace vvision {

// 错误码描述异常原因。任务的成功、失败和取消由任务图结算。
enum class ErrorCode {
    Unknown,                    // 无法分类的异常
    InvalidArgument,            // 参数不合法
    LogicError,                 // 调用顺序或内部逻辑错误
    RuntimeError,               // 未细分的运行时错误

    ConfigReadFailed,           // 无法读取配置文件
    InvalidConfig,              // 配置内容不合法
    DeviceMismatch,             // 任务、执行器或推理后端的设备不匹配
    AlgorithmNotRegistered,     // 执行器未注册所需算法
    SchedulingFailed,           // 调度策略异常或选择了无效任务
    TaskExecutionFailed,        // 任务执行过程中发生异常
    CallbackFailed              // 任务生命周期回调异常
};

[[nodiscard]] constexpr std::string_view errorCodeName(ErrorCode code) noexcept
{
    switch (code) {
    case ErrorCode::Unknown:                return "Unknown";
    case ErrorCode::InvalidArgument:        return "InvalidArgument";
    case ErrorCode::LogicError:             return "LogicError";
    case ErrorCode::RuntimeError:           return "RuntimeError";
    case ErrorCode::ConfigReadFailed:       return "ConfigReadFailed";
    case ErrorCode::InvalidConfig:          return "InvalidConfig";
    case ErrorCode::DeviceMismatch:         return "DeviceMismatch";
    case ErrorCode::AlgorithmNotRegistered: return "AlgorithmNotRegistered";
    case ErrorCode::SchedulingFailed:       return "SchedulingFailed";
    case ErrorCode::TaskExecutionFailed:    return "TaskExecutionFailed";
    case ErrorCode::CallbackFailed:         return "CallbackFailed";
    }
    return "Unknown";
}

// 项目异常。what() 提供具体原因，由处理异常的调用方决定是否记录日志。
class Error final : public std::runtime_error {
public:
    Error(ErrorCode code, const char* message)
        : std::runtime_error(message), code_(code) {}

    Error(ErrorCode code, const std::string& message)
        : std::runtime_error(message), code_(code) {}

    [[nodiscard]] ErrorCode code() const noexcept { return code_; }

private:
    ErrorCode code_;
};

// 诊断时复制异常消息，可能分配内存。跨线程传递和转抛仍使用原始 exception_ptr。
// 空指针返回 nullopt。Mock 模拟失败也可能没有异常，任务是否成功由 Result 判断。
[[nodiscard]] inline std::optional<Error> describeException(const std::exception_ptr& exception)
{
    if (!exception)
        return std::nullopt;

    try {
        std::rethrow_exception(exception);
    } catch (const Error& error) {
        return error;
    } catch (const std::invalid_argument& error) {
        return Error(ErrorCode::InvalidArgument, error.what());
    } catch (const std::logic_error& error) {
        return Error(ErrorCode::LogicError, error.what());
    } catch (const std::runtime_error& error) {
        return Error(ErrorCode::RuntimeError, error.what());
    } catch (const std::exception& error) {
        return Error(ErrorCode::Unknown, error.what());
    } catch (...) {
        return Error(ErrorCode::Unknown, "Non-standard exception");
    }
}

} // namespace vvision
