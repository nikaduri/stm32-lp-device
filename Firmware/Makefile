# Birthday device bring-up firmware, STM32U031K8U6, register level.
# Needs arm-none-eabi-gcc in PATH (the STM32CubeIDE toolchain works too).
#
#   make            build build/bringup.elf/.hex/.bin and print the size
#   make flash      program with STM32_Programmer_CLI over SWD (CON1)
#   make bottom     build/bottom/bringup_bottom.hex: bottom board only (no OLED/buttons)
#   make sleep      build/sleep/bringup_sleep.hex: full build that goes to Standby after the tests
#   make standby    build/standby/bringup_standby.hex: no tests, straight to Standby (storage)
#   make minimal    build/minimal/bringup_minimal.hex: test/minimal.c life sign only
#   make clean

TARGET  ?= bringup
BUILD   ?= build
PREFIX  ?= arm-none-eabi-
CC      := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
SIZE    := $(PREFIX)size

SRCS ?= $(wildcard src/*.c)
ASMS := startup/startup_stm32u031xx.s
LDSCRIPT := linker/STM32U031K8Ux_FLASH.ld

CPU    := -mcpu=cortex-m0plus -mthumb
DEFS   := -DSTM32U031xx $(EXTRA_DEFS)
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

bottom:
	$(MAKE) TARGET=bringup_bottom BUILD=build/bottom EXTRA_DEFS=-DBRINGUP_BOTTOM_ONLY=1

sleep:
	$(MAKE) TARGET=bringup_sleep BUILD=build/sleep EXTRA_DEFS=-DBRINGUP_AUTO_STANDBY=1

standby:
	$(MAKE) TARGET=bringup_standby BUILD=build/standby EXTRA_DEFS=-DBRINGUP_STANDBY_ONLY=1

minimal:
	$(MAKE) TARGET=bringup_minimal BUILD=build/minimal SRCS=test/minimal.c

clean:
	rm -rf build

-include $(OBJS:.o=.d)

.PHONY: all flash clean bottom sleep standby minimal
