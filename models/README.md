# 固件模型数据

存放固件直接引用的 TFLite 模型字节数组，`.cc` 定义模型数据，配套 `.h` 声明数组及字节数。

| 文件 | 用途 | 模型大小 |
|---|---|---:|
| `hello_world_float_model_data.cc/.h` | Hello World 正弦近似 FP32 模型，当前默认示例使用 | 3164 B |
| `hello_world_int8_model_data.cc/.h` | Hello World 正弦近似 INT8 模型 | 2704 B |
| `test_model/model_int8_data.cc/.h` | 自定义 INT8 模型，供算子优化实验和全量验证共用 | 15480 B |

自定义模型的导出、量化和数组生成步骤见[模型导出流程](../model_pipeline/README.md)。更新测试模型时，将生成的 `.cc` 和 `.h` 配套放入 `test_model/`，并核对推理入口中的输入输出形状、算子注册和 Arena 容量。当前优化内核按已有模型形状选择快路径，模型更新后需要重新进行[全节点逐元素验证](../src/custom_model/validation/README.md)。
