# 模型导出流程

这个目录用于在 PC 上验证自定义模型的 TFLite 导出、INT8 量化和 CH582F 固件集成流程。`model/model.py` 定义模型结构，`export_model.py` 使用随机初始化的权重导出模型，并用随机生成的样本进行量化校准。

在装有 TensorFlow 和 NumPy 的 Python 环境中，从仓库根目录运行以下命令。

```bash
python3 model_pipeline/export_model.py
```

导出文件默认写入 `model_pipeline/exported/`，包括 FP32 和全 INT8 的 `.tflite` 模型、供 TFLM 使用的 INT8 模型数组（`.h` 和 `.cc`），以及记录模型大小、算子和输入输出量化参数的 `report.json`。

如需更新固件中的测试模型，将生成的 `model_int8_data.h` 和 `model_int8_data.cc` 放到 `models/test_model/`。
