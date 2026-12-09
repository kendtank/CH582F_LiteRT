# 固件示例与模型验证

本目录保存应用入口、推理逻辑和相关分析工具。在工程根目录通过 `EXAMPLE` 选择固件入口。

| 路径 | 用途 | 构建选择 |
|---|---|---|
| [hello_world/](hello_world/README.md) | FP32 正弦近似推理，项目默认示例 | `EXAMPLE=hello_world` |
| [timing_test/](timing_test/README.md) | SysTick 与主机串口时间对照 | `EXAMPLE=timing_test` |
| [custom_model/](custom_model/README.md) | 自定义 INT8 模型推理及历轮算子优化实验 | `EXAMPLE=custom_model OPT=O2` |
| [custom_model/validation/](custom_model/validation/README.md) | 单固件比较通用与最终优化路径，完成全节点逐元素校验、性能及内存统计 | `EXAMPLE=custom_model_validation OPT=O2` |

验证最终优化组合时，按[全量验证包说明](custom_model/validation/README.md)构建、烧录并分析日志。历史整模型实验见 [A/B 对照](custom_model/ab/README.md)，逐节点性能分析见[热力图工具](custom_model/profile/README.md)，实验过程与结论见[算子优化实验](../docs/自定义模型算子优化实验.md)。

模型数组位于 [models/](../models/README.md)，CH582F 日志、计时和 USB CDC 适配位于 [platform/](../platform/README.md)。
