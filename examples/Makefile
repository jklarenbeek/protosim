# Examples Makefile
CC = avr-gcc
OBJCOPY = avr-objcopy
MCU = atmega328p
F_CPU = 16000000UL
CFLAGS = -mmcu=$(MCU) -DF_CPU=$(F_CPU) -Os -g -Wall

EXAMPLES = demo uart_echo struct_watch deep_callstack uart_interrupt reset_cause pixels weather terrarium marquee beam touche proximity foil tinyunix pinrace madclock cartographer balance brownout knudsen learn digits lightbot

all: $(EXAMPLES)

$(EXAMPLES):
	$(CC) $(CFLAGS) -o $@/$@.elf $@/$@.c -lm
	$(OBJCOPY) -O ihex -R .eeprom $@/$@.elf $@/$@.hex

clean:
	$(foreach dir, $(EXAMPLES), rm -f $(dir)/$(dir).elf $(dir)/$(dir).hex;)

.PHONY: all clean $(EXAMPLES)
