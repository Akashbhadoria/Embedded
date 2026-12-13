.RECIPEPREFIX = >
CFLAGS ?= -W -Wall -Wextra -Werror -Wundef -Wshadow -Wdouble-promotion \
          -fno-common -Wconversion -g3 -Os -ffunction-sections -fdata-sections \
          -mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16
LDFLAGS ?= -Tlink.ld -nostartfiles -nostdlib -Wl,--gc-sections -Wl,-Map=$@.map

build: firmware.elf

firmware.elf: main.c link.ld
> arm-none-eabi-gcc main.c $(CFLAGS) $(LDFLAGS) -o $@

clean:
> rm -rf firmware.*
