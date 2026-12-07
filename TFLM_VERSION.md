# TFLM 源码版本

本项目的 TFLM 源码基于上游仓库 `tensorflow/tflite-micro` 的提交 `4952ab5ce4a291ec56a8e427b45756590601d4d0`，使用 `create_tflm_tree.py -e hello_world` 生成。

生成的 `tensorflow`、`third_party` 和 `signal` 目录一并保留。

CH582F 的 `hello_world` 示例入口位于 `src/hello_world/`，使用上游示例的 FP32 模型。
