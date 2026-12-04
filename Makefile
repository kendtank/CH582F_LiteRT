PROJECT := CH582F_LiteRT
OBJDIR := obj

TOOLCHAIN ?= /usr/share/MRS3/MRS-linux-x64/resources/app/resources/linux/components/WCH/Toolchain/RISC-V Embedded GCC
PREFIX := $(TOOLCHAIN)/bin/riscv-none-embed-
CC := "$(PREFIX)gcc"
CXX := "$(PREFIX)g++"
OBJCOPY := "$(PREFIX)objcopy"
SIZE := "$(PREFIX)size"

ARCH := -march=rv32imac -mabi=ilp32
COMMON_FLAGS := $(ARCH) -Os -g -ffunction-sections -fdata-sections -fno-common -fmessage-length=0 -fsigned-char
CFLAGS := $(COMMON_FLAGS) -std=gnu99 -DDEBUG=1 -I. -Ithird_party/kissfft -IStdPeriphDriver/inc -IRVMSIS
CXXFLAGS := $(COMMON_FLAGS) -std=gnu++17 -DTF_LITE_USE_GLOBAL_CMATH_FUNCTIONS -DTF_LITE_USE_GLOBAL_MAX -DTF_LITE_USE_GLOBAL_MIN -I. -Ithird_party/flatbuffers/include -Ithird_party/kissfft -IStdPeriphDriver/inc -IRVMSIS
LDFLAGS := $(ARCH) -nostartfiles --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -Wl,--print-memory-usage -T Ld/Link.ld -Wl,-Map=$(OBJDIR)/$(PROJECT).map -L. -LStdPeriphDriver
LDLIBS := -lISP583 -lm

EXCLUDED_C := %/CH58x_usbhostClass.c %/CH58x_usbhostBase.c %/CH58x_uart3.c %/CH58x_uart2.c %/CH58x_timer3.c %/CH58x_timer2.c %/CH58x_timer1.c %/CH58x_timer0.c %/CH58x_spi0.c %/CH58x_pwm.c %/CH58x_adc.c
EXCLUDED_CC := tensorflow/lite/micro/debug_log.cc tensorflow/lite/micro/micro_time.cc tensorflow/lite/micro/system_setup.cc

C_SOURCES := $(filter-out $(EXCLUDED_C) model_pipeline/%,$(shell find . -type f -name '*.c' -print | sed 's#^./##'))
CC_SOURCES := $(filter-out model_pipeline/% $(EXCLUDED_CC),$(shell find . -type f -name '*.cc' -print | sed 's#^./##'))
CPP_SOURCES := $(filter-out model_pipeline/%,$(shell find . -type f -name '*.cpp' -print | sed 's#^./##'))
ASM_SOURCES := $(shell find . -type f \( -name '*.S' -o -name '*.s' \) -print | sed 's#^./##')

C_OBJECTS := $(patsubst %,$(OBJDIR)/%,$(C_SOURCES:.c=.o))
CC_OBJECTS := $(patsubst %,$(OBJDIR)/%,$(CC_SOURCES:.cc=.o))
CPP_OBJECTS := $(patsubst %,$(OBJDIR)/%,$(CPP_SOURCES:.cpp=.o))
ASM_OBJECTS := $(patsubst %,$(OBJDIR)/%,$(ASM_SOURCES:.S=.o))
ASM_OBJECTS := $(ASM_OBJECTS:.s=.o)
OBJECTS := $(C_OBJECTS) $(CC_OBJECTS) $(CPP_OBJECTS) $(ASM_OBJECTS)

ELF := $(OBJDIR)/$(PROJECT).elf
HEX := $(OBJDIR)/$(PROJECT).hex

.PHONY: all clean size

all: $(HEX)

$(ELF): $(OBJECTS) Ld/Link.ld StdPeriphDriver/libISP583.a
	@mkdir -p $(@D)
	$(CXX) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@
	$(SIZE) $@

$(HEX): $(ELF)
	$(OBJCOPY) -O ihex $< $@

$(OBJDIR)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/%.o: %.cc
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJDIR)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJDIR)/%.o: %.S
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/%.o: %.s
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

size: $(ELF)
	$(SIZE) $<

clean:
	rm -rf $(OBJDIR)
