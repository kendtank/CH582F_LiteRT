"""导出随机权重的 FP32/INT8 TFLite 模型，并生成 TFLM C 数组。

该脚本用于验证模型结构、量化流程和 MCU 端集成，不代表任何训练结果。
"""

from __future__ import annotations

import argparse
import importlib.util
import json
from pathlib import Path

import numpy as np
import tensorflow as tf


def load_model_module(path: Path):
    spec = importlib.util.spec_from_file_location("model_definition", path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"无法加载模型定义: {path}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def convert_float(model) -> bytes:
    converter = tf.lite.TFLiteConverter.from_keras_model(model)
    return converter.convert()


def convert_int8(model, input_shape: tuple[int, ...], samples: int, seed: int) -> bytes:
    rng = np.random.default_rng(seed)

    def representative_dataset():
        for _ in range(samples):
            sample = rng.normal(0.0, 1.0, size=input_shape).astype(np.float32)
            yield [sample[None, ...]]

    converter = tf.lite.TFLiteConverter.from_keras_model(model)
    converter.optimizations = [tf.lite.Optimize.DEFAULT]
    converter.representative_dataset = representative_dataset
    converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
    converter.inference_input_type = tf.int8
    converter.inference_output_type = tf.int8
    return converter.convert()


def write_c_array(data: bytes, symbol: str, header: Path, source: Path) -> None:
    rows = [
        ",".join(f"0x{byte:02x}" for byte in data[index : index + 16])
        for index in range(0, len(data), 16)
    ]
    header.write_text(
        "#pragma once\n\n"
        "#include <cstdint>\n\n"
        f"constexpr unsigned int {symbol}_size = {len(data)};\n"
        f"extern const unsigned char {symbol}[];\n",
        encoding="utf-8",
    )
    source.write_text(
        f'#include "{header.name}"\n\n'
        f"alignas(16) const unsigned char {symbol}[] = {{\n"
        + "\n".join(
            "  " + row + ("," if index + 1 < len(rows) else "")
            for index, row in enumerate(rows)
        )
        + "\n};\n",
        encoding="utf-8",
    )


def inspect_int8_model(data: bytes) -> dict:
    interpreter = tf.lite.Interpreter(model_content=data)
    interpreter.allocate_tensors()
    operators = []
    for details in interpreter._get_ops_details():
        op_name = details["op_name"]
        if op_name != "DELEGATE" and op_name not in operators:
            operators.append(op_name)
    input_details = interpreter.get_input_details()[0]
    output_details = interpreter.get_output_details()[0]
    return {
        "operators": operators,
        "input": {
            "shape": input_details["shape"].tolist(),
            "dtype": str(input_details["dtype"]),
            "scale": float(input_details["quantization_parameters"]["scales"][0]),
            "zero_point": int(input_details["quantization_parameters"]["zero_points"][0]),
        },
        "output": {
            "shape": output_details["shape"].tolist(),
            "dtype": str(output_details["dtype"]),
            "scale": float(output_details["quantization_parameters"]["scales"][0]),
            "zero_point": int(output_details["quantization_parameters"]["zero_points"][0]),
        },
    }


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--window-ms", type=int, default=545)
    parser.add_argument("--calibration-samples", type=int, default=100)
    parser.add_argument("--seed", type=int, default=1234)
    parser.add_argument("--output-dir", type=Path, default=Path(__file__).parent / "exported")
    args = parser.parse_args()

    model_path = Path(__file__).parent / "model" / "model.py"
    model_module = load_model_module(model_path)
    tf.keras.utils.set_random_seed(args.seed)
    model = model_module.build_model(window_ms=args.window_ms)
    input_shape = tuple(int(value) for value in model.input_shape[1:])

    args.output_dir.mkdir(parents=True, exist_ok=True)
    float_data = convert_float(model)
    int8_data = convert_int8(model, input_shape, args.calibration_samples, args.seed)

    float_path = args.output_dir / "model_float32.tflite"
    int8_path = args.output_dir / "model_int8.tflite"
    float_path.write_bytes(float_data)
    int8_path.write_bytes(int8_data)
    write_c_array(
        int8_data,
        "g_model_int8_data",
        args.output_dir / "model_int8_data.h",
        args.output_dir / "model_int8_data.cc",
    )

    report = {
        "seed": args.seed,
        "window_ms": args.window_ms,
        "input_shape": list(input_shape),
        "parameter_count": int(model.count_params()),
        "float32_tflite_bytes": len(float_data),
        "int8_tflite_bytes": len(int8_data),
        "int8": inspect_int8_model(int8_data),
    }
    (args.output_dir / "report.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
