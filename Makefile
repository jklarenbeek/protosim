# protosim Makefile

CC = gcc
CFLAGS = -Wall -O2 -I./include -I./libraries/simavr/simavr/sim -I./libraries/simavr/simavr/sim/avr

# The driver, and the simavr backend with the modules only it uses.
HOST_SRCS = src/protosim.c src/plugins.c src/stimulus.c src/uart_replay.c
AVR_SRCS = src/backend_avr.c src/stk500_uploader.c src/debug.c src/profiling.c src/ihex_loader.c src/reset.c

# Plugins (include/protosim_plugin.h). PLUGINS=1 builds bin/protosim with no
# emulator and puts simavr and Bramble in bin/plugins/ as shared libraries.
# The avr-gcc toolchain plugin is built either way. Linux and macOS only.
PLUGINS ?= 0

ifeq ($(OS),Windows_NT)
    # These recipes use cmd syntax. MinGW Make can otherwise pick up
    # Git Bash or the MSYS2 shell from PATH even when started from cmd.
    SHELL := cmd.exe
    .SHELLFLAGS := /c
    PYTHON ?= python
    ifeq ($(PLUGINS),1)
        $(error PLUGINS=1 is for Linux and macOS; Windows builds link the emulators in)
    endif
    AVR_SRCS += src/uart_com.c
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
    AVR_SRCS += src/uart_pty.c
    AVR_LIBS = $(SIMAVR_LIB) -lpthread -lelf
    # PLUGINS=1 links the same objects into the executable and the plugins,
    # so they are position independent. The built-in build is not: -fPIC
    # costs it about 7% of AVR speed.
    PIC_FLAGS = -fPIC -fno-semantic-interposition
    ifeq ($(PLUGINS),1)
        CFLAGS += $(PIC_FLAGS)
    endif
    PLUGIN_LDFLAGS = -shared -Wl,-z,defs -Wl,--version-script=scripts/plugin.map
    ifeq ($(shell uname -s),Darwin)
        PLUGIN_LDFLAGS = -dynamiclib -Wl,-undefined,error -Wl,-exported_symbol,_protosim_plugin_v1
        PLUGIN_EXT = dylib
    else
        PLUGIN_EXT = so
    endif
    LDFLAGS = -ldl
    TARGET = bin/protosim
    TOOLCHAIN_PLUGINS = bin/plugins/avr-gcc.$(PLUGIN_EXT)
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
    endif
    BRAMBLE_OBJS = $(patsubst $(BRAMBLE_DIR)/src/%.c,build/bramble/%.o,$(BRAMBLE_SRCS))
    BRAMBLE_INC = -Ibuild/bramble/include -Ibuild/bramble/include/rp2350_rv -Ibuild/bramble/include/rp2350_arm
    BRAMBLE_CFLAGS = -O2 -std=gnu99 $(BRAMBLE_INC)
    ifeq ($(PLUGINS),1)
        BRAMBLE_CFLAGS += $(PIC_FLAGS)
    endif
    RP_SRCS = src/backend_bramble.c src/bramble_peripherals.c src/bramble_pwm.c
    ifeq ($(OS),Windows_NT)
        RP_SRCS += src/bramble_win32.c src/tcp_line.c
    else
        RP_SRCS += src/pty_line.c
    endif
endif

# The circuit simulator, editor and lab moved to protocircuit. The
# PROTOSIM_CIRCUIT hooks in protosim.c and uart_replay.c stay until a plugin
# interface replaces them: protocircuit compiles them from its vendor/protosim.
AVR_OBJS = $(AVR_SRCS:.c=.o) build/sim_gdb_local.o
RP_OBJS = $(RP_SRCS:.c=.o) $(BRAMBLE_OBJS)
ifeq ($(PLUGINS),1)
    # plugins.o lists the built-in backends, so each mode has its own.
    HOST_OBJS = $(filter-out src/plugins.o,$(HOST_SRCS:.c=.o)) build/plugins-none.o
    LINKED_OBJS = $(HOST_OBJS)
    LINKED_LIBS = $(LDFLAGS) -lm
    BACKEND_PLUGINS = bin/plugins/simavr.$(PLUGIN_EXT) $(if $(RP_SRCS),bin/plugins/bramble.$(PLUGIN_EXT))
    BUILTINS =
else
    BUILTINS = -DPROTOSIM_SIMAVR $(if $(RP_SRCS),-DPROTOSIM_BRAMBLE)
    # Backend plugins left from a PLUGINS=1 build would only be skipped.
    STALE_PLUGINS = $(if $(PLUGIN_EXT),bin/plugins/simavr.$(PLUGIN_EXT) bin/plugins/bramble.$(PLUGIN_EXT))
    HOST_OBJS = $(filter-out src/plugins.o,$(HOST_SRCS:.c=.o)) build/plugins-builtin$(if $(RP_SRCS),-bramble).o
    LINKED_OBJS = $(HOST_OBJS) $(AVR_OBJS) $(RP_OBJS)
    LINKED_LIBS = $(AVR_LIBS) $(LDFLAGS) -lm
    BACKEND_PLUGINS =
endif
# For the boundary and source checks: everything that can be linked.
OBJS = $(HOST_OBJS) $(AVR_OBJS) $(RP_SRCS:.c=.o)

all: $(TARGET) $(BACKEND_PLUGINS) $(TOOLCHAIN_PLUGINS)

$(OBJS) $(BRAMBLE_OBJS) src/plugin_simavr.o src/plugin_bramble.o src/toolchain_avrgcc.o: Makefile
ifneq ($(OS),Windows_NT)
# Switching PLUGINS changes -fPIC, so the objects must be built again.
$(OBJS) $(BRAMBLE_OBJS) build/plugins-none.o src/plugin_simavr.o src/plugin_bramble.o: build/pic.flags
build/pic.flags: FORCE
	@mkdir -p build
	@echo '$(filter $(PIC_FLAGS),$(CFLAGS))' | cmp -s - $@ || echo '$(filter $(PIC_FLAGS),$(CFLAGS))' > $@
endif
# BRAMBLE can change between invocations without touching the Makefile.
build/version.h: scripts/build-info.py package.json FORCE
	$(PYTHON) scripts/build-info.py
src/protosim.o: src/protosim.c include/sim.h include/plugins.h include/protosim_plugin.h build/version.h
	$(CC) $(CFLAGS) -I./build -c $< -o $@
build/plugins-%.o: src/plugins.c include/plugins.h include/protosim_plugin.h include/sim.h Makefile
	$(CC) $(CFLAGS) $(BUILTINS) -c $< -o $@
FORCE:

# Resolve simavr's debugger symbols before libsimavr.a. The pinned listener
# otherwise binds all interfaces and announces readiness before its caller.
build/sim_gdb_local.o: libraries/simavr/simavr/sim/sim_gdb.c scripts/prepare-gdb.py include/win32_compat.h
	$(PYTHON) scripts/prepare-gdb.py $< build/sim_gdb_local.c
	$(CC) $(CFLAGS) -DSIM_GDB_COMPILE -c build/sim_gdb_local.c -o $@

$(TARGET): $(LINKED_OBJS) $(if $(filter 1,$(PLUGINS)),,check_lib)
ifeq ($(OS),Windows_NT)
	if not exist bin mkdir bin
else
	mkdir -p bin
endif
	$(CC) $(CFLAGS) -o $@ $(LINKED_OBJS) $(LINKED_LIBS)
	$(if $(STALE_PLUGINS),rm -f $(STALE_PLUGINS))

# Each plugin links what it uses and nothing from the executable (-z defs).
bin/plugins/simavr.$(PLUGIN_EXT): $(AVR_OBJS) src/plugin_simavr.o scripts/plugin.map check_lib
	mkdir -p bin/plugins
	$(CC) $(CFLAGS) $(PLUGIN_LDFLAGS) -o $@ $(AVR_OBJS) src/plugin_simavr.o $(AVR_LIBS) -lm
bin/plugins/bramble.$(PLUGIN_EXT): $(RP_OBJS) src/plugin_bramble.o scripts/plugin.map
	mkdir -p bin/plugins
	$(CC) $(CFLAGS) $(PLUGIN_LDFLAGS) -o $@ $(RP_OBJS) src/plugin_bramble.o -lm
bin/plugins/avr-gcc.$(PLUGIN_EXT): src/toolchain_avrgcc.o scripts/plugin.map
	mkdir -p bin/plugins
	$(CC) $(CFLAGS) $(PLUGIN_LDFLAGS) -o $@ src/toolchain_avrgcc.o
# The toolchain plugin is always a plugin.
src/toolchain_avrgcc.o: src/toolchain_avrgcc.c include/protosim_plugin.h build/version.h
	$(CC) $(filter-out $(PIC_FLAGS),$(CFLAGS)) $(PIC_FLAGS) -I./build -c $< -o $@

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
src/backend_avr.o: CFLAGS += -I./libraries/simavr/simavr -I./build
src/backend_avr.o: include/sim.h include/protosim_plugin.h build/version.h

# Keep the two sets of emulator headers separate.
src/backend_bramble.o: src/backend_bramble.c src/bramble_irqs.h include/sim.h include/pty_line.h include/protosim_plugin.h build/version.h
	$(CC) -Wall -O2 $(filter -fPIC -fno-semantic-interposition,$(CFLAGS)) -I./include -I./build $(BRAMBLE_INC) -DPROTOSIM_BRAMBLE -c $< -o $@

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
	-del /Q src\*.o bin\protosim.exe build\sim_gdb_local.* build\version.h build\plugins-*.o 2>nul
	@if exist build\bramble rmdir /S /Q build\bramble
	@echo Cleanup complete.
else
	rm -f src/*.o $(TARGET) build/sim_gdb_local.* build/version.h build/plugins-*.o build/pic.flags
	rm -rf build/bramble bin/plugins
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
