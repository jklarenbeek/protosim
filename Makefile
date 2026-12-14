# protosim Makefile

CC = gcc
CFLAGS = -Wall -O2 -I./include -I./libraries/simavr/simavr/sim -I./libraries/simavr/simavr/sim/avr

COMMON_SRCS = src/backend_avr.c src/stk500_uploader.c src/debug.c src/profiling.c src/ihex_loader.c src/reset.c src/stimulus.c src/uart_replay.c

ifeq ($(OS),Windows_NT)
    # These recipes use cmd syntax. MinGW Make can otherwise pick up
    # Git Bash or the MSYS2 shell from PATH even when started from cmd.
    SHELL := cmd.exe
    .SHELLFLAGS := /c
    PYTHON ?= python
    SRCS = src/protosim.c src/uart_com.c $(COMMON_SRCS)
    # Windows build: inject win32_compat.h into every compile unit (-include)
    # and link against libsimavr.a built by build-simavr-win.bat
    CFLAGS += -include ./include/win32_compat.h \
              -DPROTOSIM_BUILD=1 \
              -I$(CURDIR)/libraries/simavr/simavr/sim \
              -I$(CURDIR)/libraries/simavr/simavr/sim/avr \
              -I$(CURDIR)/include
    LDFLAGS = -static $(SIMAVR_LIB) \
              -lws2_32 \
              -lpthread \
              -lelf
    TARGET = bin/protosim.exe
else
    PYTHON ?= python3
    SRCS = src/protosim.c src/uart_pty.c $(COMMON_SRCS)
    LDFLAGS = $(SIMAVR_LIB) -lpthread -lelf
    TARGET = bin/protosim
endif

# Match simavr/Makefile.common and scripts/build-simavr-win.bat.
SIMAVR_LIB := ./libraries/simavr/simavr/obj-$(shell $(CC) -dumpmachine)/libsimavr.a

# Bramble, for the RP2040 and RP2350: its sources without its main(), built
# here. On by default where the submodule is checked out.
# BRAMBLE=0 leaves it out.
BRAMBLE_DIR = libraries/bramble
BRAMBLE ?= $(if $(wildcard $(BRAMBLE_DIR)/src/cpu.c),1,0)
ifeq ($(BRAMBLE),1)
    ifeq ($(wildcard $(BRAMBLE_DIR)/src/cpu.c),)
        $(error Initialize libraries/bramble or use BRAMBLE=0)
    endif
    BRAMBLE_SRCS = $(filter-out $(BRAMBLE_DIR)/src/main.c,$(wildcard $(BRAMBLE_DIR)/src/*.c $(BRAMBLE_DIR)/src/rp2350_rv/*.c $(BRAMBLE_DIR)/src/rp2350_arm/*.c))
    ifeq ($(OS),Windows_NT)
        # Standalone Bramble's Unix host services are not used by Protosim.
        BRAMBLE_UNIX = corepool cyw43 gdb netbridge spi_flash tapif vnet w5500 wire
        BRAMBLE_SRCS := $(filter-out $(addprefix $(BRAMBLE_DIR)/src/,$(addsuffix .c,$(BRAMBLE_UNIX))),$(BRAMBLE_SRCS))
        SRCS += src/bramble_win32.c src/tcp_line.c
    else
        SRCS += src/pty_line.c
    endif
    BRAMBLE_OBJS = $(patsubst $(BRAMBLE_DIR)/src/%.c,build/bramble/%.o,$(BRAMBLE_SRCS))
    BRAMBLE_INC = -Ibuild/bramble/include -Ibuild/bramble/include/rp2350_rv -Ibuild/bramble/include/rp2350_arm
    BRAMBLE_CFLAGS = -O2 -std=gnu99 $(BRAMBLE_INC)
    CFLAGS += -DPROTOSIM_BRAMBLE
    SRCS += src/backend_bramble.c src/bramble_peripherals.c src/bramble_pwm.c
    LDFLAGS += -lm
endif

GUI ?= 0
CIRCUIT ?= $(GUI)
ANALOG ?= 1
BUS ?= 1
SD ?= 1
PIXELS ?= 1
# Circuits use strict JSON and whole documents. Preserve UTF-8 validation
# and fast decimal conversions for the live trace reader.
JSON_CFLAGS = -DYYJSON_DISABLE_INCR_READER=1 -DYYJSON_DISABLE_UTILS=1 -DYYJSON_DISABLE_NON_STANDARD=1
ifeq ($(CIRCUIT),1)
    CFLAGS += -DPROTOSIM_CIRCUIT -Ibuild/circuit -Isrc/circuit $(JSON_CFLAGS)
    CS_OBJS = src/circuit/document.o build/circuit/yyjson.o src/circuit/worker.o src/circuit/digital.o src/circuit/current.o src/circuit/avr_pwm.o
    ifeq ($(PIXELS),1)
        CFLAGS += -DCS_PIXEL_DECODER
        CS_OBJS += src/circuit/pixels.o
    endif
    ifeq ($(ANALOG),1)
        CFLAGS += -DCS_ANALOG
        CS_OBJS += src/circuit/analog.o
    endif
    ifeq ($(BUS),1)
        CFLAGS += -DCS_BUS
        ifeq ($(SD),1)
            CFLAGS += -DCS_SD
            CS_OBJS += src/circuit/sdcard.o src/circuit/sdmedia.o
        endif
        CS_OBJS += src/circuit/bus.o src/circuit/bus_avr.o src/circuit/oled.o
        ifeq ($(BRAMBLE),1)
            CS_OBJS += src/circuit/bus_rp.o
        endif
    endif
    LDFLAGS += -lm
endif
OBJS = $(SRCS:.c=.o) build/sim_gdb_local.o $(CS_OBJS)

all: $(TARGET)

ifeq ($(GUI),1)
ifneq ($(CIRCUIT),1)
    $(error GUI=1 requires CIRCUIT=1)
endif
# Linux SDK fallback for hosts with an SDL3 runtime and unpacked headers.
# Use the normal pkg-config package wherever it is available.
ifneq ($(OS),Windows_NT)
ifeq ($(shell test -f build/circuit/SDL3/SDL.h && ! pkg-config --exists sdl3 && uname -s),Linux)
GUI_CFLAGS ?= $(shell pkg-config --cflags cairo)
GUI_LIBS ?= -l:libSDL3.so.0 $(shell pkg-config --libs cairo)
endif
endif
GUI_CFLAGS ?= $(shell pkg-config --cflags sdl3 cairo)
GUI_LIBS ?= $(shell pkg-config --libs sdl3 cairo)
GUI_COMPILE = $(CC) -std=gnu11 -O2 -Wall -Iinclude -Ibuild/circuit $(JSON_CFLAGS) $(GUI_CFLAGS)
GUI_TARGET = bin/protosim-circuit$(suffix $(TARGET))
GUI_SRCS = src/circuit/edit_core.c src/circuit/desktop.c src/circuit/editor.c src/circuit/session.c src/circuit/record.c src/circuit/view.c src/circuit/terminal.c
all: $(GUI_TARGET)
build/circuit/clay.h: scripts/circuit-deps.py
	$(PYTHON) $< clay.h
$(GUI_TARGET): $(GUI_SRCS) src/circuit/instruments.h src/circuit/record.h src/circuit/edit_core.h src/circuit/desktop.h src/circuit/models.h src/circuit/terminal.h build/circuit/clay.h src/circuit/document.o build/circuit/yyjson.o | $(TARGET)
	$(GUI_COMPILE) $(GUI_SRCS) src/circuit/document.o build/circuit/yyjson.o $(GUI_LIBS) -lm -o $@
.PHONY: test-circuit-gui test-circuit-sd
test-circuit-sd: tests/test_circuit_sd.c src/circuit/sdcard.c src/circuit/sdmedia.c src/circuit/sdcard.h | $(GUI_TARGET)
	$(CC) -std=gnu11 -Wall -O2 -Isrc/circuit $(filter %.c,$^) -o build/circuit/test-sd$(suffix $(TARGET))
	$(if $(filter Windows_NT,$(OS)),build\circuit\test-sd.exe,build/circuit/test-sd)
test-circuit-gui: test-circuit-sd $(GUI_TARGET) tests/test_circuit_gui.c tests/test_circuit_oled.c tests/test_circuit_pixels.c src/circuit/pixels.c
	$(GUI_COMPILE) -Isrc/circuit tests/test_circuit_gui.c tests/test_circuit_oled.c tests/test_circuit_pixels.c src/circuit/pixels.c src/circuit/oled.c $(filter-out src/circuit/desktop.c,$(GUI_SRCS)) src/circuit/document.o build/circuit/yyjson.o $(GUI_LIBS) -lm -o build/circuit/test-editor$(suffix $(TARGET))
	$(if $(filter Windows_NT,$(OS)),build\circuit\test-editor.exe,build/circuit/test-editor)
	$(PYTHON) tests/test_circuit_gui.py
endif

build/circuit/yyjson.h: scripts/circuit-deps.py
	$(PYTHON) $< yyjson.h
build/circuit/yyjson.c: scripts/circuit-deps.py
	$(PYTHON) $< yyjson.c
build/circuit/yyjson.o: build/circuit/yyjson.c build/circuit/yyjson.h
	$(CC) -O2 $(JSON_CFLAGS) -c $< -o $@
ifeq ($(CIRCUIT),1)
src/protosim.o $(filter src/circuit/%,$(CS_OBJS)): include/circuit.h build/circuit/yyjson.h src/circuit/worker.h include/sim.h
src/circuit/analog.o src/circuit/current.o: src/circuit/models.h
src/circuit/worker.o src/circuit/digital.o src/circuit/current.o src/circuit/bus.o: FORCE
src/circuit/worker.o src/circuit/bus.o src/circuit/bus_avr.o src/circuit/bus_rp.o src/circuit/oled.o: src/circuit/bus.h
src/circuit/worker.o src/circuit/bus.o src/circuit/sdcard.o src/circuit/sdmedia.o: src/circuit/sdcard.h
src/circuit/bus_rp.o: src/circuit/bus_rp.c build/bramble/include/emulator.h
	$(CC) -O2 -Wall -Iinclude -Ibuild/circuit $(BRAMBLE_INC) $(JSON_CFLAGS) -c src/circuit/bus_rp.c -o $@
endif

$(OBJS) $(BRAMBLE_OBJS): Makefile
# BRAMBLE can change between invocations without touching the Makefile.
src/protosim.o: src/protosim.c include/sim.h scripts/build-info.py package.json FORCE
	$(PYTHON) scripts/build-info.py
	$(CC) $(CFLAGS) -I./build -c $< -o $@
FORCE:

# Resolve simavr's debugger symbols before libsimavr.a. The pinned listener
# otherwise binds all interfaces and announces readiness before its caller.
build/sim_gdb_local.o: libraries/simavr/simavr/sim/sim_gdb.c scripts/prepare-gdb.py include/win32_compat.h
	$(PYTHON) scripts/prepare-gdb.py $< build/sim_gdb_local.c
	$(CC) $(CFLAGS) -DSIM_GDB_COMPILE -c build/sim_gdb_local.c -o $@

$(TARGET): $(OBJS) $(BRAMBLE_OBJS) check_lib
ifeq ($(OS),Windows_NT)
	if not exist bin mkdir bin
else
	mkdir -p bin
endif
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(BRAMBLE_OBJS) $(LDFLAGS)

ifeq ($(OS),Windows_NT)
# Windows: use cmd.exe mkdir
bin:
	if not exist bin mkdir bin
endif

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

src/protosim.o src/uart_replay.o: include/uart_replay.h
src/uart_replay.o: FORCE
src/backend_avr.o src/profiling.o: include/profiling.h include/protosim_core.h
# simavr generates sim_core_decl.h in simavr/ on Unix and simavr/sim/ on Windows.
src/backend_avr.o: CFLAGS += -I./libraries/simavr/simavr
src/backend_avr.o: include/sim.h

# Keep the two sets of emulator headers separate.
src/backend_bramble.o: src/backend_bramble.c src/bramble_irqs.h include/sim.h include/pty_line.h
	$(CC) -Wall -O2 -I./include $(BRAMBLE_INC) -DPROTOSIM_BRAMBLE -c $< -o $@

src/bramble_peripherals.o src/bramble_win32.o src/bramble_pwm.o: src/%.o: src/%.c
	$(CC) -Wall $(BRAMBLE_CFLAGS) -c $< -o $@

ifeq ($(BRAMBLE),1)
# Both direct and nested includes of emulator.h must see the same cpu_state_t.
$(BRAMBLE_OBJS) src/backend_bramble.o src/bramble_win32.o src/bramble_peripherals.o src/bramble_pwm.o: build/bramble/include/emulator.h
build/bramble/include/emulator.h: $(BRAMBLE_DIR)/include/emulator.h scripts/prepare-bramble.py \
    $(wildcard $(BRAMBLE_DIR)/include/*.h $(BRAMBLE_DIR)/include/*/*.h) | bramble-dirs
	$(PYTHON) scripts/prepare-bramble.py $< $@
ifeq ($(OS),Windows_NT)
build/bramble/devtools.o: BRAMBLE_CFLAGS += -include include/bramble_timeout_win32.h
build/bramble/devtools.o: include/bramble_timeout_win32.h
build/bramble/storage.o: BRAMBLE_CFLAGS += -include io.h -Dfsync=_commit
endif
bramble-dirs:
ifeq ($(OS),Windows_NT)
	@if not exist build\bramble\rp2350_rv mkdir build\bramble\rp2350_rv
	@if not exist build\bramble\rp2350_arm mkdir build\bramble\rp2350_arm
else
	@mkdir -p build/bramble/rp2350_rv build/bramble/rp2350_arm
endif
endif

# a UART write of Bramble passes through the backend first (backend_bramble.c)
build/bramble/uart.o: $(BRAMBLE_DIR)/src/uart.c
	$(CC) $(BRAMBLE_CFLAGS) -Duart_write32=bramble_uart_write32_hw -Duart_read32=bramble_uart_read32_hw -c $< -o $@

# Adapt the interrupt banks, clocks, GPIO, PWM, SPI and exclusive monitor in build copies only.
# Keep the SIO spinlock redirection in backend_bramble.c.
build/bramble/cpu.o: BRAMBLE_CFLAGS += -Dspinlock_release=bramble_spinlock_release_hw
ADAPTED_OBJS = build/bramble/cpu.o build/bramble/instructions.o build/bramble/nvic.o build/bramble/membus.o build/bramble/gpio.o build/bramble/pwm.o build/bramble/spi.o build/bramble/rp2350_rv/rp2350_periph.o
src/bramble_peripherals.o: src/bramble_spi.h
src/backend_bramble.o build/bramble/cpu.o: src/bramble_timers.h
src/backend_bramble.o src/bramble_pwm.o build/bramble/membus.o build/bramble/gpio.o: src/bramble_gpio.h
src/backend_bramble.o src/bramble_pwm.o src/bramble_peripherals.o: src/bramble_pwm.h
src/bramble_pwm.o: src/bramble_irqs.h
$(ADAPTED_OBJS): build/bramble/%.o: $(BRAMBLE_DIR)/src/%.c scripts/prepare-bramble.py src/bramble_irqs.h src/bramble_exclusive.h
	$(PYTHON) scripts/prepare-bramble.py $< $(@:.o=.c)
	$(CC) $(BRAMBLE_CFLAGS) -I$(BRAMBLE_DIR)/src -Isrc -c $(@:.o=.c) -o $@

# Keep the M33 transfers in the same translation unit as Bramble's decoder.
build/bramble/thumb32.o: src/bramble_thumb32.c src/bramble_exclusive.h $(BRAMBLE_DIR)/src/thumb32.c
	$(CC) $(BRAMBLE_CFLAGS) -I$(BRAMBLE_DIR)/src -c $< -o $@

# Route addresses before Bramble strips the atomic alias bits. Rebuild both
# callers when upgrading from the old TIMER0 redirection in rp2350_periph.o.
build/bramble/membus.o build/bramble/rp2350_rv/rp2350_periph.o: Makefile
build/bramble/membus.o: BRAMBLE_CFLAGS += -Dclocks_read32=sim_clocks_read32 -Dclocks_write32=sim_clocks_write32 \
    -Dpwm_read32=sim_pwm_read32 -Dpwm_write32=sim_pwm_write32 \
    -Drp2350_periph_read32=sim_rp2350_read32 -Drp2350_periph_write32=sim_rp2350_write32

build/bramble/%.o: $(BRAMBLE_DIR)/src/%.c
	$(CC) $(BRAMBLE_CFLAGS) -c $< -o $@

ifeq ($(BRAMBLE),1)
# cmd.exe parses the first slash in an unquoted command as an option.
TEST_EXE = build/bramble/$(subst -,_,$@)$(suffix $(TARGET))
RUN_TEST = $(if $(filter Windows_NT,$(OS)),$(subst /,\,$(TEST_EXE)),$(TEST_EXE))

.PHONY: test-rp2-sram
test-rp2-sram: tests/test_rp2_sram.c build/bramble/elf.o
	$(CC) $(BRAMBLE_CFLAGS) -Wall -Wextra $^ -o $(TEST_EXE)
	$(RUN_TEST)

.PHONY: test-pwm-clock
test-pwm-clock: tests/test_pwm_clock.c src/bramble_pwm.o build/bramble/gpio.o build/bramble/pwm.o
	$(CC) $(BRAMBLE_CFLAGS) -Wall -Wextra -Isrc $^ -o $(TEST_EXE)
	$(RUN_TEST)

.PHONY: test-spi-loopback
test-spi-loopback: tests/test_spi_loopback.c build/bramble/spi.o src/bramble_spi.h
	$(CC) $(BRAMBLE_CFLAGS) -Wall -Wextra -Isrc $(filter %.c %.o,$^) -o $(TEST_EXE)
	$(RUN_TEST)
endif

check_lib:
ifeq ($(OS),Windows_NT)
	@if not exist "$(subst /,\,$(SIMAVR_LIB))" ( \
		echo Error: $(SIMAVR_LIB) not found. Run scripts\build-simavr-win.bat with the same toolchain. & \
		exit 1 )
else
	@if [ ! -f "$(SIMAVR_LIB)" ]; then \
		echo "Error: $(SIMAVR_LIB) not found. Run npm run setup with the same compiler."; \
		exit 1; \
	fi
endif

clean:
ifeq ($(OS),Windows_NT)
	-del /Q src\circuit\*.o build\circuit\*.o bin\protosim-circuit.exe 2>nul
	-del /Q src\*.o bin\protosim.exe build\sim_gdb_local.* build\version.h 2>nul
	@if exist build\bramble rmdir /S /Q build\bramble
	@echo Cleanup complete.
else
	rm -f src/circuit/*.o build/circuit/*.o bin/protosim-circuit
	rm -f src/*.o $(TARGET) build/sim_gdb_local.* build/version.h
	rm -rf build/bramble
	rm -rf *.elf *.hex
	@echo "Cleanup complete."
endif

.PHONY: all clean check_lib compiledb bramble-dirs FORCE

compiledb:
ifeq ($(OS),Windows_NT)
	powershell -ExecutionPolicy Bypass -File scripts\generate_compdb.ps1
else
	bash scripts/generate_compdb.sh
endif
