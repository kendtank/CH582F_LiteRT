# CH582F TFLM Hello World

这是项目默认构建的固件示例。它在 CH582F 上运行 FP32 模型，对四个输入执行正弦近似推理，并通过 USB CDC 输出结果。

## 构建与烧录

在仓库根目录执行以下命令。若 MounRiver Studio 安装在其他位置，将 `MRS_TOOLCHAIN` 改为实际的 RISC-V GCC 工具链目录。

```bash
export MRS_TOOLCHAIN="/usr/share/MRS3/MRS-linux-x64/resources/app/resources/linux/components/WCH/Toolchain/RISC-V Embedded GCC"
make -j"$(nproc)"
```

烧录文件为 `obj/CH582F_LiteRT.hex`。USB ISP 烧录步骤见[构建烧录日志命令](../../构建烧录日志命令.md#usb-isp-烧录)。

## 查看实机日志

烧录后连接开发板，确认 USB CDC 枚举的串口，再用 `picocom` 打开。若设备编号不同，将 `/dev/ttyACM0` 替换为实际路径。

```bash
ls /dev/ttyACM*
picocom -b 115200 /dev/ttyACM0
```

以下是 CH582F 实测的一轮完整输出。

```text
hello_world x=0 y_milli=26 error_milli=26 time_us=5984
hello_world x=1000 y_milli=863 error_milli=21 time_us=6356
hello_world x=3000 y_milli=127 error_milli=13 time_us=6527
hello_world x=5000 y_milli=-956 error_milli=2 time_us=6517
hello_world: passed
```

`x`、`y_milli` 和 `error_milli` 分别是输入（弧度）、模型输出和绝对误差乘以 1000 后的整数。`time_us` 的单位是微秒。四个输入的绝对误差均不超过 `0.05` 时，会打印 `hello_world: passed`。
