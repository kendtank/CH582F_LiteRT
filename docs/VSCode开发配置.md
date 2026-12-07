# 使用 VS Code 开发 CH582F

本文记录本项目在 Ubuntu 上的开发方式：安装 MounRiver Studio（MRS）获取沁恒提供的交叉编译器和配套工具，然后使用普通 VS Code 编辑、编译项目。

MRS 不需要作为日常编辑器使用。它在这里主要提供 RISC-V GCC 交叉编译器、GCC 的 C++/链接/转换工具，以及 WCH SDK 和 OpenOCD。

> 项目已经验证过这种方式可以独立完成 CH582F 固件构建。

## 1. 安装工具链

安装 MRS 后，先确认工具链存在。

```bash
TOOLCHAIN="/usr/share/MRS3/MRS-linux-x64/resources/app/resources/linux/components/WCH/Toolchain/RISC-V Embedded GCC"
"$TOOLCHAIN/bin/riscv-none-embed-gcc" --version
```

预期输出类似：

```text
riscv-none-embed-gcc (xPack GNU RISC-V Embedded GCC, 64-bit) 8.2.0
```

MRS 3 可能同时安装 GCC 12 或其他版本，但本工程的 MRS 配置使用 GCC 8.2.0。

如果 MRS 安装在其他目录，可以在执行 `make` 时覆盖工具链路径：

```bash
make TOOLCHAIN="/你的/MRS安装目录/Toolchain/RISC-V Embedded GCC"
```

工具链目录中应包含：

```text
bin/riscv-none-embed-gcc
bin/riscv-none-embed-g++
bin/riscv-none-embed-gdb
bin/riscv-none-embed-objcopy
bin/riscv-none-embed-size
```

## 2. VS Code 配置

安装 VS Code 的微软 **C/C++** 扩展，然后打开项目：

```bash
code /你的项目目录/CH582F_LiteRT
```

项目内的 `.vscode/c_cpp_properties.json` 已经配置了 CH582F 使用的 RISC-V 编译器、`gnu99`/`gnu++17`、工程头文件路径和当前工程宏定义。


## 3. 使用 Makefile 编译

项目根目录的 `Makefile` 已经把 MRS 工程配置转换为普通命令行构建规则，包含：

- `rv32imac` 架构和 `ilp32` ABI；
- C 的 `gnu99` 和 C++ 的 `gnu++17`；
- CH582F 驱动、TFLM、模型和信号处理源文件；
- MRS 工程中明确排除的驱动文件和 TFLM 默认平台实现；
- `Startup/startup_CH583.S`；
- `Ld/Link.ld` 和 `StdPeriphDriver/libISP583.a`；
- `--specs=nano.specs`、`--specs=nosys.specs` 和 `--gc-sections`。

首次构建：

```bash
cd /你的项目目录/CH582F_LiteRT
make -j4
```

也可以根据 CPU 核数并行构建：

```bash
make -j"$(nproc)"
```

清理构建产物：

```bash
make clean
```

查看 ELF 的 Flash 和 RAM 占用：

```bash
make size
```


## 4. 使用 VS Code 构建任务

项目内的 `.vscode/tasks.json` 已经将 `CH582F: build` 设置为默认构建任务。在 VS Code 中按：

```text
Ctrl+Shift+B
```

选择 `CH582F: build`，VS Code 会在项目根目录执行 `make`。编译错误会通过 GCC problem matcher 显示在 Problems 面板中。

清理任务可以在命令面板中运行：

```text
Tasks: Run Task -> CH582F: clean
```

## 5. 构建输出

成功构建后，输出文件位于 `obj/`：

```text
obj/CH582F_LiteRT.elf   ELF 调试文件
obj/CH582F_LiteRT.hex   可用于烧录的 Intel HEX 文件
obj/CH582F_LiteRT.map   链接映射和内存布局
```

`obj/` 是生成目录，已经在 `.gitignore` 中排除，不需要提交到版本库。删除 `obj/` 不会影响项目，重新执行 `make` 即可生成。

本项目一次完整验证结果：

```text
FLASH: 133640 / 448 KB  29.13%
RAM:    25992 / 32 KB   79.32%
```

实际占用会随着源代码、模型和编译选项变化。


## 6. 与 MRS 工程保持一致

当前 Makefile 使用 MRS 工程中的目标和链接配置：

- `rv32imac`、`ilp32`、`gnu99`、`gnu++17`；
- `Ld/Link.ld`、`StdPeriphDriver/libISP583.a` 和 `-lm`；
- `--specs=nano.specs`、`--specs=nosys.specs`、`--gc-sections`；
- 自定义启动文件和 `platform/ch582f/c_runtime_hooks.c`；
- 排除 `model_pipeline/`、TFLM 默认平台实现和 MRS 配置中排除的 CH58x 驱动文件。

`--gc-sections` 会在链接阶段移除通常未被引用的函数和数据，因此普通未使用代码不会进入最终 ELF/HEX。被启动代码、全局构造函数或链接脚本保留的内容仍可能进入固件。

> 注意：编译和烧录是两个步骤；Makefile 只生成固件，不自动下载到芯片。

本项目原有的 `CH582F_LiteRT.launch` 使用 WCH-Link 和 MRS 自带的 OpenOCD，主要用于 GDB 调试和下载配置。后续可以根据实际硬件选择 WCH-Link 或 USB ISP：

- WCH-Link：使用 MRS 自带 OpenOCD 和 `riscv-none-embed-gdb`；
- USB ISP：使用 WCH 的 ISP 命令行工具烧录 `obj/CH582F_LiteRT.hex`。

当前文档固定的是 VS Code 编译流程，烧录方式需要和实际连接的硬件对应。



## 7. 常见问题

### 找不到编译器

先确认 MRS 的安装路径：

```bash
find /usr/share/MRS3 -name riscv-none-embed-gcc -type f 2>/dev/null
```

然后传入正确的工具链目录：

```bash
make TOOLCHAIN="正确的路径/Toolchain/RISC-V Embedded GCC"
```

### 路径中有空格

MRS 的工具链路径包含 `RISC-V Embedded GCC` 空格。项目 Makefile 已经对编译器、链接器和转换工具路径做了引号处理，不要手动删除引号。

### 出现 `_init` 或 `_fini` 未定义

项目中的 `platform/ch582f/c_runtime_hooks.c` 提供了空的 `_init()` 和 `_fini()`。确认这个文件没有被从 Makefile 的源文件列表中排除。

### 出现 TFLM 函数重复定义

CH582F 平台实现已经替代 TFLM 的默认实现。Makefile 排除了：

```text
tensorflow/lite/micro/debug_log.cc
tensorflow/lite/micro/micro_time.cc
tensorflow/lite/micro/system_setup.cc
```

同时保留 `platform/ch582f/` 下的项目实现。新增平台实现时，需要同步检查是否有默认实现重复参与链接。
