# MRS 工程编译与链接逻辑

本文解释本项目使用的 沁恒 MRS3 managed build 如何从工程配置生成 Makefile，再由交叉编译器生成 CH582F 固件。

理解这条链路后，添加 TFLM 源码、头文件路径、宏和平台实现就不再是“一头雾水”。

## 1. 总体流程

```text
.project / .cproject
          |
          | MRS CDT Managed Build 生成
          v
obj/makefile + 各目录 subdir.mk + sources.mk
          |
          | make -j20 all
          v
.c/.cc/.S  --编译-->  obj/**/*.o
          |
          | riscv-none-embed-g++ + Ld/Link.ld
          v
CH582F_LiteRT.elf
          |
          | riscv-none-embed-objcopy
          v
CH582F_LiteRT.hex
```

> 注意: `obj/` 是构建输出和自动生成文件目录。里面的 Makefile 不应手动修改；需要修改源文件、宏、include 路径或链接参数时，应修改 MRS 工程配置或工程源文件，然后让 MRS 重新生成它们。

## 2. `.project` 和 `.cproject`

### `.project`

`.project` 描述 Eclipse/MRS 工程的类型和构建器。例如本工程从 C 工程切换为 C/C++ 工程后，增加了 C++ nature，MRS 才接受 `.cc` 文件进入编译队列。

### `.cproject`

`.cproject` 是主要的编译配置文件，包含：

- C、C++ 和汇编编译器配置；
- C/C++ 宏定义；
- 头文件搜索路径；
- 编译优化和目标架构参数；
- 链接脚本、库搜索路径和链接器选项；
- 哪些目录作为源目录，以及哪些文件被排除。

例如当前 C++ 编译参数最终被 MRS 生成到 `obj/makefile` 的 `FLAGS_CPP`：

```text
-march=rv32imac -mabi=ilp32
-DTF_LITE_USE_GLOBAL_CMATH_FUNCTIONS
-DTF_LITE_USE_GLOBAL_MAX
-DTF_LITE_USE_GLOBAL_MIN
-I".../CH582F_LiteRT"
-I".../third_party/flatbuffers/include"
-I".../third_party/kissfft"
-std=gnu++11 ... -std=gnu++17
```

真正判断配置是否生效，应查看生成的 `obj/makefile` 或具体 `subdir.mk` 中的实际命令，而不是只看 MRS 界面。

### `.wvproj` 与 `.launch`

`CH582F_LiteRT.wvproj` 是 MRS 工程描述文件，本工程中为 JSON 格式，包含芯片型号、工具链、工程类型等信息。

`CH582F_LiteRT.launch` 是调试启动配置，包含 GDB、OpenOCD、WCH-Link、下载和复位等设置。它不是烧录固件；`.hex` 由编译链接后的 `.elf` 转换得到。

`.project` 和 `.cproject` 以点开头，在 Linux 下默认隐藏；可用 `ls -la` 或文件管理器的 Ctrl+H 查看。

## 3. 源文件如何进入构建

MRS 会扫描 `.c`、`.cc`、`.cpp`、`.S` 等源文件，并在每个目录生成 `subdir.mk`。例如 `obj/src/subdir.mk` 会列出：

```make
C_SRCS += ../src/Main.c ...
CC_SRCS += ../src/cpp17_check.cc ...
OBJS += ./src/Main.o ./src/cpp17_check.o ...
```

随后生成对应规则：

```make
src/%.o: ../src/%.c ...
    riscv-none-embed-gcc ... -c "$<"

src/%.o: ../src/%.cc ...
    riscv-none-embed-g++ ... -c "$<"
```

因此：

- `.c` 通常由 `riscv-none-embed-gcc` 编译；
- `.cc/.cpp` 通常由 `riscv-none-embed-g++` 编译；
- 每个源文件先变成一个 `.o`；
- 只有进入 `OBJS` 的目标文件才会参与最终链接。

TFLM 的源码目录被加入工程后，MRS 为每个目录生成自己的 `subdir.mk`，例如 `tensorflow/lite/micro/kernels/subdir.mk`。这就是为什么源码可以直接集成到 MRS，而不需要先生成 `libtflm.a`。

## 4. 编译阶段的头文件搜索路径和 `#include`

例如代码中的：

```cpp
#include "tensorflow/lite/micro/micro_interpreter.h"
```

不会自动搜索整个工程。`-I` 是传给编译器的头文件搜索目录选项，来源是 `.cproject` 中 C Compiler 或 C++ Compiler 的 **Include paths (-I)** 配置。MRS 读取 `.cproject` 后，把这些目录转换成实际编译命令中的 `-I"..."` 参数，写入 `obj/makefile` 的 `FLAGS_C` 或 `FLAGS_CPP`。

编译器会在每个 `-I` 指定的目录下拼接这段相对路径。因此必须有：

```text
-I<工程根目录>
```

这样编译器才能找到：

```text
<工程根目录>/tensorflow/lite/micro/micro_interpreter.h
```

本项目的 C++ 配置还需要：

```text
-I<工程根目录>/third_party/flatbuffers/include
-I<工程根目录>/third_party/kissfft
```

本项目当前使用的是**混合路径**：工程根目录在 `.cproject` 中使用绝对路径 `/home/kend/Guanxin/work/CH58X/WorkSpeace/CH582F_LiteRT`；`third_party/flatbuffers/include` 和 `third_party/kissfft` 在 `.cproject` 中填写为 `../...`，MRS 生成实际命令时将它们展开为工程下的绝对路径。因此最终的 `obj/makefile` 中全部表现为绝对路径。

之前填写 `..` 时，MRS 将它解析成工程的上一级；填写 `${workspace_loc:/${ProjName}}` 时，MRS 没有把它展开到 `FLAGS_CPP`，导致工程根目录没有出现在实际命令中。改成当前工程绝对路径后，`obj/makefile` 中出现了正确的 `-I"/home/.../CH582F_LiteRT"`，问题才解决。这个写法绑定当前电脑，工程移动或换电脑后需要调整；后续应在 MRS 中验证可移植的工程变量写法。判断配置是否生效，以 `obj/makefile` 的 `FLAGS_CPP` 为准。

## 5. 编译选项、宏和链接选项

### 编译选项

编译选项只影响源文件编译。例如：

- `-std=gnu++17`：启用 GNU C++17；
- `-fno-exceptions`：关闭 C++ 异常（这是可选示例，不代表当前已启用）；
- `-fno-rtti`：关闭 RTTI（这是可选示例，不代表当前已启用）；
- `-ffunction-sections -fdata-sections`：将函数和数据分段，配合链接器回收未使用内容；
- `-DTF_LITE_USE_GLOBAL_MAX`：定义 TFLM 兼容宏。

### 链接选项

链接阶段使用所有目标文件、链接脚本和库：

```make
riscv-none-embed-g++ ... \
  -T ".../Ld/Link.ld" \
  -nostartfiles \
  -Xlinker --gc-sections \
  -L".../StdPeriphDriver" \
  ... \
  -o CH582F_LiteRT.elf \
  $(OBJS) $(LIBS)
```

重点：

- `-T Ld/Link.ld` 定义 Flash、RAM 和各段布局；
- `-nostartfiles` 表示不自动链接标准启动文件；本工程显式编译并使用自己的启动代码；
- `--gc-sections` 删除没有被引用的函数和数据段；
- `$(OBJS)` 是 Make 变量，展开为各个 `subdir.mk` 收集的 `.o` 文件路径；
- `$(LIBS)` 是 Make 变量，定义在 `obj/objects.mk`，当前展开为 `-lISP583 -lm`；
- 最终必须有且只有一个有效的 `main` 和每个接口的可用实现。

在当前工程中，`obj/src/subdir.mk`、`obj/tensorflow/.../subdir.mk`、`obj/models/subdir.mk` 等文件分别追加自己的 `OBJS +=`；这些目标文件路径汇总后由 `obj/makefile` 的 ELF 规则展开。`OBJS` 不是工程根目录下某个名为 `OBJS` 的文件，而是 Make 变量。

`obj/objects.mk` 当前包含：

```make
USER_OBJS :=
LIBS := -lISP583 -lm
```

`-lISP583` 让链接器在 `-L` 指定的目录中查找 `libISP583.a`，`-lm` 查找工具链的 `libm.a`。`LIBS` 只表示外部库选项，当前 TFLM 是通过各目录的 `OBJS` 直接参与链接。

## 6. 启动文件与 C++ 初始化

因为工程使用自己的 `Startup/startup_CH583.S`，它负责：

1. 设置栈和全局指针；
2. 将代码和数据从 Flash 拷贝到 RAM；
3. 清零 BSS；
4. 配置中断和向量；
5. 调用 `__libc_init_array`，执行初始化数组中的函数；
6. 跳转到 `main()`。

第 5 步会执行注册在初始化数组中的函数，包括需要动态初始化的 C++ 全局对象构造函数。静态常量初始化则由数据装载或清零完成。缺少这一步时，C++ 文件仍可能编译和链接，但依赖动态初始化的对象无法按预期初始化。

`Ld/Link.ld` 中的 `.init_array` 保存这些初始化函数；启动代码调用 `__libc_init_array` 才会遍历并执行它们。

## 7. TFLM 平台接口的芯片适配

官方要求最终链接时能够找到以下头文件声明对应的函数实现：

- `debug_log.h`：`DebugLog()`、`DebugVsnprintf()`；
- `micro_time.h`：`ticks_per_second()`、`GetCurrentTimeTicks()`；
- `system_setup.h`：`InitializeTarget()`。

“Replace”并不要求文件必须物理放在原目录，也不要求必须修改官方文件。实现可以放在工程任意目录，只要：

1. 头文件声明能被包含；
2. 实现文件进入构建；
3. 默认实现没有同时参与链接，避免重复定义；
4. 所使用的符号在最终链接时能够解析。

本项目当前状态：

| 接口文件 | 当前实现 | 状态 |
| --- | --- | --- |
| `debug_log.cc` | `platform/ch582f/tflm_debug_log.cc`，通过 USB CDC 输出 | 已替换并验证 |
| `micro_time.cc` | 使用官方默认实现，返回 0 | 可编译，未完成真实计时 |
| `system_setup.cc` | 使用官方默认空实现 | 可编译，当前初始化由应用完成 |

因此，当前日志使用 CH582F 实现，计时和系统初始化仍使用默认实现。空初始化在应用已完成所需初始化时可以是有意设计；若需要在该接口中初始化硬件，再替换它。若要真实计时或启用性能分析，则需排除默认 `micro_time.cc` 并提供准确的时钟实现。

## 8. 三个关键工具

`riscv-none-embed-gcc` 是 RISC-V C 编译器，把 `Main.c` 编译为 `Main.o`。`riscv-none-embed-g++` 是 C++ 编译器和链接驱动；最终命令中的 `riscv-none-embed-g++ ... -T Ld/Link.ld ... $(OBJS) $(LIBS)` 将所有目标文件、库和链接脚本组合成 ELF，`-T` 指定 Flash、RAM 和各段布局。它在链接阶段不是重新编译所有 C++ 源码。

`riscv-none-embed-objcopy` 是目标文件格式转换工具。MRS 执行 `riscv-none-embed-objcopy -O ihex CH582F_LiteRT.elf CH582F_LiteRT.hex`，从适合调试的 ELF 中提取可加载段，转换为烧录常用的 Intel HEX；它不会重新编译或链接。

## 9. MRS 工程目录和文件速查

| 路径 | 作用 |
| --- | --- |
| `src/` | 本项目应用入口、测试代码和调用 TFLM 的代码 |
| `platform/ch582f/` | 本项目的 CH582F 平台适配 |
| `models/` | 本项目使用的模型数据和接口 |
| `tensorflow/` | TFLM 官方核心和参考算子源码 |
| `third_party/` | TFLM 生成树的第三方依赖 |
| `signal/` | TFLM 生成树中的信号处理源码 |
| `StdPeriphDriver/` | WCH 芯片 SDK 驱动和库 |
| `RVMSIS/` | RISC-V 底层支持 |
| `Startup/` | 原 MRS/WCH 工程的启动汇编和中断向量 |
| `Ld/Link.ld` | 原 MRS/WCH 工程的链接脚本 |
| `.project`、`.cproject` | MRS 工程与构建配置 |
| `.template`、`*.wvproj`、`*.launch` | MRS 模板、项目描述、调试配置 |
| `obj/` | MRS 自动生成的 Makefile、依赖和目标文件 |
| `*.elf`、`*.hex` | 调试链接结果、烧录镜像 |

MRS 原有工程文件主要包括 `StdPeriphDriver/`、`RVMSIS/`、`Startup/`、`Ld/`、`.project`、`.cproject`、`.template`、`.wvproj`、`.launch` 和原始 `src/`。

本次移植新增或接入的内容主要包括 `tensorflow/`、`third_party/`、`signal/`、`platform/ch582f/`、`models/` 以及 TFLM 相关的 `src/` 文件。


## 10. `Startup/startup_CH583.S`

这是 CH582F 复位后的软件入口，使用 RISC-V 汇编。它设置 `gp` 和 `sp`，把 `.highcode`、`.data` 从 Flash 复制到 RAM，清零 `.bss`，配置中断和陷阱向量，调用 `__libc_init_array`，再把 `main` 写入 `mepc` 并通过 `mret` 进入 C 入口。`Ld/Link.ld` 提供 `_data_lma`、`_data_vma`、`_sbss`、`_ebss` 和 `_eusrstack` 等符号。由于使用 `-nostartfiles`，启动汇编、链接脚本和运行库钩子共同承担标准启动文件的职责。

## 11. MRS 规则、致谢和许可证

README 保留项目目标和快速入口，详细 MRS 规则集中在本文。修改构建配置应修改 `.cproject` 或 MRS 界面，不直接编辑 `obj/`；修改后刷新工程，必要时 Clean，再通过 `obj/makefile` 检查实际命令。

本项目使用 [TensorFlow Lite Micro](https://github.com/tensorflow/tflite-micro) 及其第三方依赖，感谢 TensorFlow/TFLM 团队和贡献者提供的框架、工具与文档；同时感谢 [MounRiver Studio](https://www.mounriver.com/) 团队提供 CH58x 的 IDE、工具链和构建环境。
TFLM 许可证文本保存在根目录 `TFLM_LICENSE`。TFLM、MRS/WCH SDK、模型数据和自有代码可能适用不同许可证；再分发时应分别遵守对应版权和许可证要求，不应将第三方代码表述为项目原创，并应确认模型权重和训练数据的发布许可。

## 12. 如何排查构建问题

建议顺序：

1. 先看 MRS 控制台输出的第一条 `error:` 或 `fatal error:`，不要从并行构建产生的最后一条错误开始处理；
2. 头文件错误检查 `obj/makefile` 的 `FLAGS_C/FLAGS_CPP` 中是否有正确的 `-I`；
3. 未定义引用检查对应实现是否出现在相关目录的 `obj/.../subdir.mk`，以及是否被 `.cproject` 的排除规则排除；
4. 检查 `obj/objects.mk` 中的 `LIBS`，确认所需 `-l...` 库和 `-L...` 库目录已配置；
5. 重复定义检查默认实现和平台实现是否同时进入 `OBJS`；
6. 链接成功后检查 `.map`、`size` 和内存区域统计。

不要直接编辑 `obj/makefile`。它会在下一次 MRS 生成时被覆盖；应修改 `.cproject` 或源文件，再重新生成构建文件。

在工程根目录可执行以下只读命令，观察 MRS 的实际结果：

```bash
rg '^FLAGS_(C|CPP|LD)' obj/makefile
rg -n 'hello_world_check|riscv-none-embed-g\+\+' obj/src/subdir.mk
rg -n 'debug_log\.cc' obj/tensorflow/lite/micro/subdir.mk
```

第三条用于确认默认日志文件是否仍在该目录的构建清单中；无匹配通常意味着它已被排除。实际构建目录和生成文件要以当前活动配置为准。

## 13. 与 ESP-IDF 的对应关系

可以把两者这样对应理解：

| ESP-IDF | MRS managed build |
| --- | --- |
| `CMakeLists.txt` | `.cproject` + MRS 工程设置 |
| CMake 生成的构建目录 `build/` | `obj/` |
| `idf_component_register(SRCS ...)` | MRS 扫描源目录并生成 `subdir.mk` |
| `INCLUDE_DIRS` | C/C++ Compiler 的 `-I` 路径 |
| `REQUIRES` / 组件依赖 | 头文件路径、目标文件和库的构建关系 |
| `target_link_libraries` | Linker 的库、库路径和 `$(OBJS)` |
| linker script | `Ld/Link.ld` |

MRS 不使用一个单独的项目级 CMake 文件，而是从 Eclipse CDT 的工程配置生成 Makefile。理解 `obj/makefile` 和 `subdir.mk`，就能看清 MRS 实际执行的编译和链接命令。
