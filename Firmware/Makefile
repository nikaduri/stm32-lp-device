# Birthday device bring-up firmware, STM32U031K8U6, register level.
# Needs arm-none-eabi-gcc in PATH (the STM32CubeIDE toolchain works too).
#
#   make            build build/bringup.elf/.hex/.bin and print the size
#   make flash      program with STM32_Programmer_CLI over SWD (CON1)
#   make clean

TARGET  := bringup
BUILD   := build
PREFIX  ?= arm-none-eabi-
CC      := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
SIZE    := $(PREFIX)size

SRCS := $(wildcard src/*.c)
ASMS := startup/startup_stm32u031xx.s
LDSCRIPT := linker/STM32U031K8Ux_FLASH.ld

CPU    := -mcpu=cortex-m0plus -mthumb
DEFS   := -DSTM32U031xx
INCS   := -Iinc -IDrivers/CMSIS/Include -IDrivers/CMSIS/Device/ST/STM32U0xx/Include
CFLAGS := $(CPU) $(DEFS) $(INCS) -Os -g3 -std=c11 -Wall -Wextra -Wno-unused-parameter \
          -ffunction-sections -fdata-sections -fno-common -MMD -MP
LDFLAGS := $(CPU) -T$(LDSCRIPT) --specs=nano.specs \
           -Wl,--gc-sections -Wl,-Map=$(BUILD)/$(TARGET).map -Wl,--print-memory-usage

OBJS := $(SRCS:%.c=$(BUILD)/%.o) $(ASMS:%.s=$(BUILD)/%.o)

all: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).hex $(BUILD)/$(TARGET).bin
	$(SIZE) $<

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) $(CPU) -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS) $(LDSCRIPT)
	$(CC) $(OBJS) $(LDFLAGS) -o $@

$(BUILD)/$(TARGET).hex: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@

flash: $(BUILD)/$(TARGET).hex
	STM32_Programmer_CLI -c port=SWD mode=UR -w $< -v -rst

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)

.PHONY: all flash clean
