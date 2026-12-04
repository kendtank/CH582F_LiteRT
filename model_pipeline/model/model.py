"""轻量音频二分类 Keras 模型。"""

from __future__ import annotations


SAMPLE_RATE = 16000
FRAME_LENGTH = 400
FRAME_HOP = 160
MEL_BANDS = 40


def frame_count_for_window(window_ms: int) -> int:
    """按 logmel 的分帧配置计算给定窗口对应的 Log-Mel 帧数。"""
    if window_ms <= 0:
        raise ValueError("window_ms 必须大于 0")
    sample_count = SAMPLE_RATE * window_ms // 1000
    if sample_count < FRAME_LENGTH:
        raise ValueError("窗口必须至少包含一个完整的 25 ms 分析帧")
    return 1 + (sample_count - FRAME_LENGTH) // FRAME_HOP


def build_model(window_ms: int = 545, frame_count: int | None = None):
    """创建固定输入尺寸的轻量二分类网络。

    输入为 [帧数, 40, 1] 的 float32 Log-Mel。
    训练和量化前应使用训练集统计量标准化特征；
    不要用验证集或测试集拟合标准化参数。
    输出概率，推理端阈值由验证集确定。
    """
    try:
        import tensorflow as tf
    except ImportError as exc:
        raise RuntimeError("构建该模型需要安装 TensorFlow") from exc

    frames = (
        frame_count_for_window(window_ms)
        if frame_count is None
        else frame_count
    )
    if frames <= 0:
        raise ValueError("frame_count 必须大于 0")

    layers = tf.keras.layers
    inputs = layers.Input(shape=(frames, MEL_BANDS, 1), name="logmel")

    x = layers.Conv2D(
        12, 3, strides=(2, 2), padding="same", use_bias=False, name="stem_conv"
    )(inputs)
    x = layers.BatchNormalization(name="stem_bn")(x)
    x = layers.ReLU(max_value=6.0, name="stem_relu6")(x)

    for index, (channels, stride) in enumerate(
        ((24, (2, 1)), (32, (2, 2)), (48, (2, 2))), start=1
    ):
        x = layers.DepthwiseConv2D(
            3,
            strides=stride,
            padding="same",
            use_bias=False,
            name="block{}_depthwise".format(index),
        )(x)
        x = layers.BatchNormalization(name="block{}_dw_bn".format(index))(x)
        x = layers.ReLU(max_value=6.0, name="block{}_dw_relu6".format(index))(x)
        x = layers.Conv2D(
            channels,
            1,
            padding="same",
            use_bias=False,
            name="block{}_pointwise".format(index),
        )(x)
        x = layers.BatchNormalization(name="block{}_pw_bn".format(index))(x)
        x = layers.ReLU(max_value=6.0, name="block{}_pw_relu6".format(index))(x)

    x = layers.GlobalAveragePooling2D(name="global_average_pool")(x)
    x = layers.Dense(24, use_bias=False, name="classifier_dense")(x)
    x = layers.BatchNormalization(name="classifier_bn")(x)
    x = layers.ReLU(max_value=6.0, name="classifier_relu6")(x)
    outputs = layers.Dense(1, activation="sigmoid", name="probability")(x)

    model = tf.keras.Model(inputs=inputs, outputs=outputs, name="tiny_model_wch")
    model.compile(
        optimizer=tf.keras.optimizers.Adam(learning_rate=1e-3),
        loss="binary_crossentropy",
        metrics=[
            tf.keras.metrics.BinaryAccuracy(name="accuracy"),
            tf.keras.metrics.Precision(name="precision"),
            tf.keras.metrics.Recall(name="recall"),
        ],
    )
    return model


if __name__ == "__main__":
    try:
        import tensorflow as tf
    except RuntimeError as error:
        print(error)
    except ImportError:
        print("构建模型需要安装 TensorFlow")
    else:
        for duration in (545,):
            network = build_model(window_ms=duration)
            frames = frame_count_for_window(duration)
            float32_weight_bytes = sum(
                weight.numpy().nbytes for weight in network.weights
            )
            int8_weight_bytes = network.count_params()

            print("\n=== {} ms 输入模型 ===".format(duration))
            print("Log-Mel 输入：{} x {} x 1".format(frames, MEL_BANDS))
            print("参数量：{:,}".format(network.count_params()))
            print("FP32 权重大小：{:,} 字节 ({:.2f} KiB)".format(
                float32_weight_bytes, float32_weight_bytes / 1024
            ))
            print("INT8 权重估算：{:,} 字节 ({:.2f} KiB)".format(
                int8_weight_bytes, int8_weight_bytes / 1024
            ))
            print("说明：INT8 数值只估算权重，不含 TFLite 模型结构、量化参数和对齐开销。")
            network.summary()


"""
=== 545 ms 输入模型 ===
Log-Mel 输入：53 x 40 x 1
参数量：5,321
FP32 权重大小：21,284 字节 (20.79 KiB)
INT8 权重估算：5,321 字节 (5.20 KiB)
说明：INT8 数值只估算权重，不含 TFLite 模型结构、量化参数和对齐开销。
Model: "tiny_model_wch"
┏━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━┳━━━━━━━━━━━━━━━━━━━━━━━━━━━━━┳━━━━━━━━━━━━━━━━━┓
┃ Layer (type)                         ┃ Output Shape                ┃         Param # ┃
┡━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━╇━━━━━━━━━━━━━━━━━━━━━━━━━━━━━╇━━━━━━━━━━━━━━━━━┩
│ logmel (InputLayer)                  │ (None, 53, 40, 1)           │               0 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ stem_conv (Conv2D)                   │ (None, 27, 20, 12)          │             108 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ stem_bn (BatchNormalization)         │ (None, 27, 20, 12)          │              48 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ stem_relu6 (ReLU)                    │ (None, 27, 20, 12)          │               0 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block1_depthwise (DepthwiseConv2D)   │ (None, 14, 20, 12)          │             108 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block1_dw_bn (BatchNormalization)    │ (None, 14, 20, 12)          │              48 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block1_dw_relu6 (ReLU)               │ (None, 14, 20, 12)          │               0 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block1_pointwise (Conv2D)            │ (None, 14, 20, 24)          │             288 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block1_pw_bn (BatchNormalization)    │ (None, 14, 20, 24)          │              96 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block1_pw_relu6 (ReLU)               │ (None, 14, 20, 24)          │               0 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block2_depthwise (DepthwiseConv2D)   │ (None, 7, 10, 24)           │             216 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block2_dw_bn (BatchNormalization)    │ (None, 7, 10, 24)           │              96 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block2_dw_relu6 (ReLU)               │ (None, 7, 10, 24)           │               0 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block2_pointwise (Conv2D)            │ (None, 7, 10, 32)           │             768 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block2_pw_bn (BatchNormalization)    │ (None, 7, 10, 32)           │             128 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block2_pw_relu6 (ReLU)               │ (None, 7, 10, 32)           │               0 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block3_depthwise (DepthwiseConv2D)   │ (None, 4, 5, 32)            │             288 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block3_dw_bn (BatchNormalization)    │ (None, 4, 5, 32)            │             128 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block3_dw_relu6 (ReLU)               │ (None, 4, 5, 32)            │               0 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block3_pointwise (Conv2D)            │ (None, 4, 5, 48)            │           1,536 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block3_pw_bn (BatchNormalization)    │ (None, 4, 5, 48)            │             192 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ block3_pw_relu6 (ReLU)               │ (None, 4, 5, 48)            │               0 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ global_average_pool                  │ (None, 48)                  │               0 │
│ (GlobalAveragePooling2D)             │                             │                 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ classifier_dense (Dense)             │ (None, 24)                  │           1,152 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ classifier_bn (BatchNormalization)   │ (None, 24)                  │              96 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ classifier_relu6 (ReLU)              │ (None, 24)                  │               0 │
├──────────────────────────────────────┼─────────────────────────────┼─────────────────┤
│ probability (Dense)             │ (None, 1)                   │              25 │
└──────────────────────────────────────┴─────────────────────────────┴─────────────────┘
 Total params: 5,321 (20.79 KB)
 Trainable params: 4,905 (19.16 KB)
 Non-trainable params: 416 (1.62 KB)
"""