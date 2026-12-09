PROJECT := CH582F_LiteRT
PROJECT_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
EXAMPLE ?= hello_world
OPT ?= Os
ifneq ($(OPT),Os)
ifneq ($(OPT),O2)
$(error Unknown OPT '$(OPT)'. Use Os or O2.)
endif
endif
EXAMPLES := hello_world custom_model custom_model_validation timing_test
ifeq ($(filter $(EXAMPLE),$(EXAMPLES)),)
$(error Unknown EXAMPLE '$(EXAMPLE)'. Use one of: $(EXAMPLES).)
endif
AB ?=
AB_TRACE ?= 0
NODE2_PAIR ?= 0
CONV_C2 ?= 0
NODE2_UNROLL4 ?= 0
POINTWISE_UNROLL4 ?= 0
CONV_ZERO_POINT ?= 0
DEPTHWISE_SPATIAL_PAIR ?= 0
ifneq ($(AB),)
ifneq ($(EXAMPLE)/$(OPT),custom_model/O2)
$(error AB requires EXAMPLE=custom_model OPT=O2.)
endif
override CONV_ZERO_POINT := $(if $(filter conv-d,$(AB)),1,0)
override DEPTHWISE_SPATIAL_PAIR := $(if $(filter conv-d c4-depthwise-pair,$(AB)),1,0)
ifneq ($(filter $(AB),optimized node2-pair conv-c2 node2-unroll4 pointwise-unroll4 conv-d c4-depthwise-pair),)
ifeq ($(AB),node2-pair)
override NODE2_PAIR := 1
else
override NODE2_PAIR := 0
endif
override CONV_C2 := $(if $(filter conv-c2 node2-unroll4 pointwise-unroll4 conv-d c4-depthwise-pair,$(AB)),1,0)
override NODE2_UNROLL4 := $(if $(filter node2-unroll4,$(AB)),1,0)
override POINTWISE_UNROLL4 := $(if $(filter pointwise-unroll4 conv-d c4-depthwise-pair,$(AB)),1,0)
override POINTWISE := 1
override POINTWISE_NODE4 := 1
override POINTWISE_NODE6 := 1
override STEM_CONV := 1
override DEPTHWISE_NODE1 := 1
override DEPTHWISE_ALL := 1
override MEAN_NODE7 := 1
else ifeq ($(AB),reference)
override POINTWISE_UNROLL4 := 0
override NODE2_UNROLL4 := 0
override CONV_C2 := 0
override NODE2_PAIR := 0
override POINTWISE := 0
override POINTWISE_NODE4 := 0
override POINTWISE_NODE6 := 0
override STEM_CONV := 0
override DEPTHWISE_NODE1 := 0
override DEPTHWISE_ALL := 0
override MEAN_NODE7 := 0
else
$(error AB must be reference, optimized, node2-pair, conv-c2, node2-unroll4, pointwise-unroll4, conv-d, or c4-depthwise-pair.)
endif
override FC_NODES := 0
override PROFILE := 0
endif

VALIDATION_SIZE ?= dual
ifeq ($(EXAMPLE),custom_model_validation)
ifneq ($(AB),)
$(error AB is not used by custom_model_validation.)
endif
ifneq ($(OPT),O2)
$(error custom_model_validation requires OPT=O2.)
endif
ifeq ($(filter $(VALIDATION_SIZE),dual baseline optimized),)
$(error VALIDATION_SIZE must be dual, baseline, or optimized.)
endif
override POINTWISE := 1
override POINTWISE_NODE4 := 1
override POINTWISE_NODE6 := 1
override STEM_CONV := 1
override DEPTHWISE_NODE1 := 1
override DEPTHWISE_ALL := 1
override CONV_C2 := 1
override POINTWISE_UNROLL4 := 1
override CONV_ZERO_POINT := 0
override DEPTHWISE_SPATIAL_PAIR := 1
override MEAN_NODE7 := 1
ifeq ($(VALIDATION_SIZE),baseline)
VALIDATION_SIZE_FLAGS := -DCH582F_VALIDATION_SIZE_BASELINE
else ifeq ($(VALIDATION_SIZE),optimized)
VALIDATION_SIZE_FLAGS := -DCH582F_VALIDATION_SIZE_OPTIMIZED
endif
endif
ifneq ($(AB_TRACE),0)
ifneq ($(AB_TRACE),1)
$(error AB_TRACE must be 0 or 1.)
endif
ifeq ($(AB),)
$(error AB_TRACE requires an AB variant.)
endif
endif
PROFILE ?= 0
ifeq ($(PROFILE),1)
ifneq ($(EXAMPLE)/$(OPT),custom_model/O2)
$(error PROFILE=1 requires EXAMPLE=custom_model OPT=O2.)
endif
PROFILE_FLAGS := -DCH582F_MODEL_PROFILE
else ifneq ($(PROFILE),0)
$(error Unknown PROFILE '$(PROFILE)'. Use 0 or 1.)
endif
POINTWISE ?= 0
ifneq ($(POINTWISE),0)
ifeq ($(filter $(POINTWISE),1 2),)
$(error POINTWISE must be 0 (reference), 1 (fast), or 2 (compare).)
endif
ifneq ($(filter $(EXAMPLE)/$(OPT),custom_model/O2 custom_model_validation/O2),$(EXAMPLE)/$(OPT))
$(error POINTWISE requires EXAMPLE=custom_model or custom_model_validation with OPT=O2.)
endif
ifeq ($(POINTWISE)/$(PROFILE),2/1)
$(error POINTWISE=2 cannot be used for profiling.)
endif
endif
ifeq ($(NODE2_PAIR),1)
ifeq ($(POINTWISE),0)
$(error NODE2_PAIR=1 requires POINTWISE=1 or POINTWISE=2.)
endif
ifeq ($(POINTWISE)/$(POINTWISE_NODE4),2/1)
$(error NODE2_PAIR=1 with POINTWISE=2 must check node 2 only.)
endif
NODE2_PAIR_FLAGS := -DCH582F_NODE2_PAIR
else ifneq ($(NODE2_PAIR),0)
$(error NODE2_PAIR must be 0 or 1.)
endif
POINTWISE_NODE4 ?= 0
ifeq ($(POINTWISE_NODE4),1)
ifeq ($(POINTWISE),0)
$(error POINTWISE_NODE4=1 requires POINTWISE=1 or POINTWISE=2.)
endif
NODE4_FLAGS := -DCH582F_POINTWISE_NODE4
else ifneq ($(POINTWISE_NODE4),0)
$(error POINTWISE_NODE4 must be 0 or 1.)
endif
POINTWISE_NODE6 ?= 0
ifeq ($(POINTWISE_NODE6),1)
ifneq ($(POINTWISE_NODE4),1)
$(error POINTWISE_NODE6=1 requires POINTWISE_NODE4=1.)
endif
NODE6_FLAGS := -DCH582F_POINTWISE_NODE6
else ifneq ($(POINTWISE_NODE6),0)
$(error POINTWISE_NODE6 must be 0 or 1.)
endif
STEM_CONV ?= 0
ifeq ($(STEM_CONV),1)
ifneq ($(POINTWISE_NODE6),1)
$(error STEM_CONV=1 requires POINTWISE_NODE6=1.)
endif
STEM_FLAGS := -DCH582F_STEM_CONV
else ifneq ($(STEM_CONV),0)
$(error STEM_CONV must be 0 or 1.)
endif
DEPTHWISE_NODE1 ?= 0
ifeq ($(DEPTHWISE_NODE1),1)
ifneq ($(STEM_CONV),1)
$(error DEPTHWISE_NODE1=1 requires STEM_CONV=1.)
endif
DEPTHWISE_FLAGS := -DCH582F_DEPTHWISE_NODE1
else ifneq ($(DEPTHWISE_NODE1),0)
$(error DEPTHWISE_NODE1 must be 0 or 1.)
endif
DEPTHWISE_ALL ?= 0
ifeq ($(DEPTHWISE_ALL),1)
ifneq ($(DEPTHWISE_NODE1),1)
$(error DEPTHWISE_ALL=1 requires DEPTHWISE_NODE1=1.)
endif
DEPTHWISE_FLAGS += -DCH582F_DEPTHWISE_ALL
else ifneq ($(DEPTHWISE_ALL),0)
$(error DEPTHWISE_ALL must be 0 or 1.)
endif
ifeq ($(CONV_C2),1)
ifneq ($(DEPTHWISE_ALL)/$(NODE2_PAIR),1/0)
$(error CONV_C2=1 requires the full convolution set and NODE2_PAIR=0.)
endif
CONV_C2_FLAGS := -DCH582F_CONV_C2
else ifneq ($(CONV_C2),0)
$(error CONV_C2 must be 0 or 1.)
endif
ifeq ($(NODE2_UNROLL4),1)
ifneq ($(CONV_C2),1)
$(error NODE2_UNROLL4=1 requires CONV_C2=1.)
endif
NODE2_UNROLL4_FLAGS := -DCH582F_NODE2_UNROLL4
else ifneq ($(NODE2_UNROLL4),0)
$(error NODE2_UNROLL4 must be 0 or 1.)
endif
ifeq ($(POINTWISE_UNROLL4),1)
ifneq ($(CONV_C2)/$(NODE2_UNROLL4),1/0)
$(error POINTWISE_UNROLL4=1 requires CONV_C2=1 and NODE2_UNROLL4=0.)
endif
POINTWISE_UNROLL4_FLAGS := -DCH582F_POINTWISE_UNROLL4
else ifneq ($(POINTWISE_UNROLL4),0)
$(error POINTWISE_UNROLL4 must be 0 or 1.)
endif
ifeq ($(CONV_ZERO_POINT),1)
CONV_D_FLAGS += -DCH582F_CONV_ZERO_POINT
else ifneq ($(CONV_ZERO_POINT),0)
$(error CONV_ZERO_POINT must be 0 or 1.)
endif
ifeq ($(DEPTHWISE_SPATIAL_PAIR),1)
CONV_D_FLAGS += -DCH582F_DEPTHWISE_SPATIAL_PAIR
else ifneq ($(DEPTHWISE_SPATIAL_PAIR),0)
$(error DEPTHWISE_SPATIAL_PAIR must be 0 or 1.)
endif
ifneq ($(CONV_D_FLAGS),)
ifneq ($(POINTWISE_UNROLL4),1)
$(error CONV_ZERO_POINT=1 and DEPTHWISE_SPATIAL_PAIR=1 each require POINTWISE_UNROLL4=1.)
endif
endif
MEAN_NODE7 ?= 0
ifneq ($(MEAN_NODE7),0)
ifeq ($(filter $(MEAN_NODE7),1 2),)
$(error MEAN_NODE7 must be 0 (reference), 1 (fast), or 2 (compare).)
endif
ifneq ($(POINTWISE)/$(DEPTHWISE_ALL),1/1)
$(error MEAN_NODE7 requires POINTWISE=1 DEPTHWISE_ALL=1.)
endif
ifeq ($(MEAN_NODE7)/$(PROFILE),2/1)
$(error MEAN_NODE7=2 cannot be used for profiling.)
endif
endif
FC_NODES ?= 0
ifneq ($(FC_NODES),0)
ifeq ($(filter $(FC_NODES),1 2),)
$(error FC_NODES must be 0 (reference), 1 (fast), or 2 (compare).)
endif
ifneq ($(MEAN_NODE7),1)
$(error FC_NODES requires MEAN_NODE7=1.)
endif
ifeq ($(FC_NODES)/$(PROFILE),2/1)
$(error FC_NODES=2 cannot be used for profiling.)
endif
endif
OBJDIR ?= $(PROJECT_ROOT)/obj$(if $(filter-out hello_world,$(EXAMPLE)),/$(EXAMPLE))$(if $(filter O2,$(OPT)),/O2)$(if $(filter 1,$(PROFILE)),/profile)$(if $(filter 1,$(POINTWISE)),/pointwise)$(if $(filter 2,$(POINTWISE)),/pointwise-check)$(if $(filter 1,$(POINTWISE_NODE6)),/node6,$(if $(filter 1,$(POINTWISE_NODE4)),/node4))$(if $(filter 1,$(STEM_CONV)),/stem)$(if $(filter 1,$(DEPTHWISE_NODE1)),/depthwise1)$(if $(filter 1,$(DEPTHWISE_ALL)),/all)$(if $(filter 1,$(MEAN_NODE7)),/mean7)$(if $(filter 2,$(MEAN_NODE7)),/mean7-check)$(if $(filter 1,$(FC_NODES)),/fc89)$(if $(filter 2,$(FC_NODES)),/fc89-check)$(if $(filter 1,$(NODE2_PAIR)),/node2-pair)$(if $(filter 1,$(CONV_C2)),/conv-c2)$(if $(filter 1,$(NODE2_UNROLL4)),/node2-unroll4)$(if $(filter 1,$(POINTWISE_UNROLL4)),/pointwise-unroll4)$(if $(filter 1,$(CONV_ZERO_POINT)),/conv-zero-point)$(if $(filter 1,$(DEPTHWISE_SPATIAL_PAIR)),/depthwise-spatial-pair)
ifneq ($(AB),)
OBJDIR := $(PROJECT_ROOT)/obj/custom_model/O2/ab/$(AB)$(if $(filter 1,$(AB_TRACE)),-trace)
endif
ifeq ($(EXAMPLE),custom_model_validation)
OBJDIR := $(PROJECT_ROOT)/obj/custom_model_validation/O2/$(VALIDATION_SIZE)
endif
OTHER_EXAMPLES := $(addprefix src/,$(addsuffix /%,$(filter-out $(EXAMPLE),$(EXAMPLES))))
ifeq ($(EXAMPLE),custom_model)
OTHER_EXAMPLES += src/custom_model/validation/%
else ifeq ($(EXAMPLE),custom_model_validation)
OTHER_EXAMPLES := $(filter-out src/custom_model/%,$(OTHER_EXAMPLES))
OTHER_EXAMPLES += src/custom_model/main.cc
endif

MRS_TOOLCHAIN ?= /usr/share/MRS3/MRS-linux-x64/resources/app/resources/linux/components/WCH/Toolchain/RISC-V Embedded GCC
TOOLCHAIN ?= $(MRS_TOOLCHAIN)
TOOLCHAIN_PREFIX ?= riscv-none-embed-
PREFIX := $(TOOLCHAIN)/bin/$(TOOLCHAIN_PREFIX)
CC := "$(PREFIX)gcc"
CXX := "$(PREFIX)g++"
OBJCOPY := "$(PREFIX)objcopy"
SIZE := "$(PREFIX)size"

ifeq ($(wildcard $(PROJECT_ROOT)/Makefile),)
$(error PROJECT_ROOT does not contain Makefile: $(PROJECT_ROOT))
endif
ifneq ($(filter clean,$(MAKECMDGOALS)),clean)
ifeq ($(shell test -x "$(PREFIX)gcc" && echo yes),)
$(error RISC-V GCC not found: $(PREFIX)gcc. Set MRS_TOOLCHAIN or TOOLCHAIN.)
endif
endif

ARCH := -march=rv32imac -mabi=ilp32
COMMON_FLAGS := $(ARCH) -$(OPT) -g -ffunction-sections -fdata-sections -fno-common -fmessage-length=0 -fsigned-char
CFLAGS := $(COMMON_FLAGS) -std=gnu99 -DDEBUG=1 -I$(PROJECT_ROOT) -I$(PROJECT_ROOT)/third_party/kissfft -I$(PROJECT_ROOT)/StdPeriphDriver/inc -I$(PROJECT_ROOT)/RVMSIS
CXXFLAGS := $(COMMON_FLAGS) -std=gnu++17 -DTF_LITE_USE_GLOBAL_CMATH_FUNCTIONS -DTF_LITE_USE_GLOBAL_MAX -DTF_LITE_USE_GLOBAL_MIN -I$(PROJECT_ROOT) -I$(PROJECT_ROOT)/third_party/flatbuffers/include -I$(PROJECT_ROOT)/third_party/kissfft -I$(PROJECT_ROOT)/StdPeriphDriver/inc -I$(PROJECT_ROOT)/RVMSIS
LDFLAGS := $(ARCH) -nostartfiles --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -Wl,--print-memory-usage -T $(PROJECT_ROOT)/Ld/Link.ld -Wl,-Map=$(OBJDIR)/$(PROJECT).map -L$(PROJECT_ROOT) -L$(PROJECT_ROOT)/StdPeriphDriver
LDLIBS := -lISP583 -lm

EXCLUDED_C := %/CH58x_usbhostClass.c %/CH58x_usbhostBase.c %/CH58x_uart3.c %/CH58x_uart2.c %/CH58x_timer3.c %/CH58x_timer2.c %/CH58x_timer1.c %/CH58x_timer0.c %/CH58x_spi0.c %/CH58x_pwm.c %/CH58x_adc.c
EXCLUDED_CC := tensorflow/lite/micro/debug_log.cc tensorflow/lite/micro/micro_time.cc tensorflow/lite/micro/system_setup.cc

C_SOURCES := $(filter-out $(EXCLUDED_C) model_pipeline/% examples/diagnostics/%,$(shell cd $(PROJECT_ROOT) && find . -type f -name '*.c' -print | sed 's#^./##'))
CC_SOURCES := $(filter-out model_pipeline/% examples/diagnostics/% $(OTHER_EXAMPLES) $(EXCLUDED_CC),$(shell cd $(PROJECT_ROOT) && find . -type f -name '*.cc' -print | sed 's#^./##'))
CPP_SOURCES := $(filter-out model_pipeline/% examples/diagnostics/%,$(shell cd $(PROJECT_ROOT) && find . -type f -name '*.cpp' -print | sed 's#^./##'))
ASM_SOURCES := $(shell cd $(PROJECT_ROOT) && find . -type f \( -name '*.S' -o -name '*.s' \) -print | sed 's#^./##')

C_OBJECTS := $(patsubst %,$(OBJDIR)/%,$(C_SOURCES:.c=.o))
CC_OBJECTS := $(patsubst %,$(OBJDIR)/%,$(CC_SOURCES:.cc=.o))
CPP_OBJECTS := $(patsubst %,$(OBJDIR)/%,$(CPP_SOURCES:.cpp=.o))
ASM_OBJECTS := $(patsubst %,$(OBJDIR)/%,$(ASM_SOURCES:.S=.o))
ASM_OBJECTS := $(ASM_OBJECTS:.s=.o)
OBJECTS := $(C_OBJECTS) $(CC_OBJECTS) $(CPP_OBJECTS) $(ASM_OBJECTS)

ELF := $(OBJDIR)/$(PROJECT).elf
HEX := $(OBJDIR)/$(PROJECT).hex

ifeq ($(PROFILE),1)
ifneq ($(MAKECMDGOALS),clean)
ifneq ($(shell $(CC) -dumpfullversion),8.2.0)
$(error PROFILE=1 requires GCC 8.2.0.)
endif
endif
$(OBJDIR)/src/custom_model/main.o: CXXFLAGS += $(PROFILE_FLAGS)
$(OBJDIR)/src/custom_model/main.o: $(PROJECT_ROOT)/src/custom_model/operator_profiler.h
endif

ifneq ($(POINTWISE),0)
ifneq ($(MAKECMDGOALS),clean)
ifneq ($(shell $(CC) -dumpfullversion),8.2.0)
$(error POINTWISE requires GCC 8.2.0.)
endif
endif
$(OBJDIR)/src/custom_model/main.o: CXXFLAGS += -DCH582F_POINTWISE_MODE=$(POINTWISE) $(NODE4_FLAGS) $(NODE6_FLAGS) $(STEM_FLAGS) $(DEPTHWISE_FLAGS) $(NODE2_PAIR_FLAGS) $(CONV_C2_FLAGS) $(NODE2_UNROLL4_FLAGS) $(POINTWISE_UNROLL4_FLAGS) $(CONV_D_FLAGS)
$(OBJDIR)/src/custom_model/main.o: $(PROJECT_ROOT)/src/custom_model/pointwise_conv.h
ifeq ($(DEPTHWISE_NODE1),1)
$(OBJDIR)/src/custom_model/main.o: $(PROJECT_ROOT)/src/custom_model/depthwise_fast.h
endif
endif

ifneq ($(MEAN_NODE7),0)
$(OBJDIR)/src/custom_model/main.o: CXXFLAGS += -DCH582F_MEAN_NODE7=$(MEAN_NODE7)
$(OBJDIR)/src/custom_model/main.o: $(PROJECT_ROOT)/src/custom_model/mean_fast.h
endif

ifneq ($(FC_NODES),0)
$(OBJDIR)/src/custom_model/main.o: CXXFLAGS += -DCH582F_FC_NODES=$(FC_NODES)
$(OBJDIR)/src/custom_model/main.o: $(PROJECT_ROOT)/src/custom_model/fully_connected_fast.h
endif

ifneq ($(AB),)
ifneq ($(MAKECMDGOALS),clean)
ifneq ($(shell $(CC) -dumpfullversion),8.2.0)
$(error AB requires GCC 8.2.0.)
endif
endif
$(OBJDIR)/src/custom_model/main.o: CXXFLAGS += -DCH582F_AB_VARIANT=\"$(AB)\" -DCH582F_AB_TRACE=$(AB_TRACE)
$(OBJDIR)/src/custom_model/main.o: $(PROJECT_ROOT)/src/custom_model/ab/benchmark.h
endif

ifeq ($(EXAMPLE),custom_model_validation)
$(OBJDIR)/src/custom_model/validation/main.o: CXXFLAGS += -DCH582F_POINTWISE_MODE=1 $(NODE4_FLAGS) $(NODE6_FLAGS) $(STEM_FLAGS) $(DEPTHWISE_FLAGS) $(CONV_C2_FLAGS) $(POINTWISE_UNROLL4_FLAGS) $(CONV_D_FLAGS) -DCH582F_MEAN_NODE7=1 $(VALIDATION_SIZE_FLAGS)
$(OBJDIR)/src/custom_model/validation/main.o: $(PROJECT_ROOT)/src/custom_model/validation/operators.h $(PROJECT_ROOT)/src/custom_model/pointwise_conv.h $(PROJECT_ROOT)/src/custom_model/depthwise_fast.h $(PROJECT_ROOT)/src/custom_model/mean_fast.h
endif

.DEFAULT_GOAL := all
.PHONY: all clean size

all: $(HEX)

$(ELF): $(OBJECTS) $(PROJECT_ROOT)/Makefile $(PROJECT_ROOT)/Ld/Link.ld $(PROJECT_ROOT)/StdPeriphDriver/libISP583.a
	@mkdir -p $(@D)
	$(CXX) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@
	$(SIZE) $@

$(HEX): $(ELF)
	$(OBJCOPY) -O ihex $< $@

$(OBJDIR)/%.o: $(PROJECT_ROOT)/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/%.o: $(PROJECT_ROOT)/%.cc
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJDIR)/%.o: $(PROJECT_ROOT)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJDIR)/%.o: $(PROJECT_ROOT)/%.S
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/%.o: $(PROJECT_ROOT)/%.s
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

size: $(ELF)
	$(SIZE) $<

clean:
	rm -rf $(OBJDIR)
