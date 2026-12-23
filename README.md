# Hailo Edge AI · Mock 任务流

`pipeline_demo` 生成虚拟图像，按 [config.yaml](config.yaml) 创建任务，通过 FIFO 策略派发到 CPU、NPU 和 GPU 队列。三个执行器都运行 `MockAlgorithm`，用可配置的延时和失败率模拟计算，无需相机、推理设备或模型文件。

## 运行

在已安装 Docker 和 Compose 的 ARM64 树莓派上，从项目根目录启动演示。

```sh
docker compose run --rm --build pipeline
```

Compose 以只读方式挂载 `config.yaml`。仅修改配置时，重新执行 `docker compose run --rm pipeline` 即可。

也可在具备 C++17、CMake 3.16 及以上版本、OpenCV Core、spdlog 和 yaml-cpp 的环境中直接构建。

```sh
cmake -S . -B build -DBUILD_TESTING=OFF
cmake --build build --target pipeline_demo --parallel 2
./build/pipeline_demo config.yaml
```

旧测试仍使用重构前的接口，默认关闭。

## 默认任务图

```text
detect (NPU)
├── track (CPU)
├── classify (GPU)
└── plate (NPU)
    └── ocr (CPU)
```

`after` 为空的任务在帧初始化时创建。其他任务只在前置任务成功时创建。设备队列满或关闭时，调度器取消对应任务，其他分支继续执行。控制台按帧登记顺序输出结果。

默认输入 30 帧，每帧 5 个阶段。全部成功时，预期汇总如下。

```text
[summary] input=30 submitted=30 rejected=0 output=30 missing=0 completed=150 failed=0 cancelled=0
```

- `rejected` 表示未被输入队列接收的帧数，`missing` 表示已提交但没有输出的帧数。
- `completed`、`failed` 和 `cancelled` 按已创建的任务计数。未创建的后继不会计入取消数。
- 将 `output.per_task` 改为 `true` 可查看每个任务的名称、设备和终态。将 `plate` 的 `fail_rate` 改为 `1.0` 可观察到 `ocr` 不再派生，`track` 和 `classify` 仍会执行。
