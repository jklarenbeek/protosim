# Run from the repository root with the Emscripten SDK on PATH.
# Use the native device switches and sources. Never mix native and Wasm objects.
.DEFAULT_GOAL := web-engine
CIRCUIT = 1
include Makefile
OUT = build/web
AVR = libraries/simavr/simavr
CORE = $(addprefix $(AVR)/cores/sim_,mega328.c mega2560.c tiny85.c megax8.c tinyx5.c)
SIM = $(wildcard $(AVR)/sim/avr_*.c) $(addprefix $(AVR)/sim/sim_,avr.c cmds.c core.c cycle_timers.c elf.c hex.c interrupts.c io.c irq.c utils.c vcd_file.c)
ENGINE = src/protosim.c $(COMMON_SRCS) $(filter-out src/circuit/bus_rp.c,$(CS_OBJS:.o=.c)) \
  web/engine/host.c web/engine/elf.c $(CORE) $(SIM)
FLAGS = -O2 -Iweb/engine -Ibuild -I$(AVR)/cores $(filter-out -Wall,$(CFLAGS)) -DPROTOSIM_WEB
LINK = -Wl,--wrap=elf_read_firmware -Wl,--wrap=fgets \
  -sINVOKE_RUN=0 -sEXPORTED_FUNCTIONS=_main,_protosim_advance,_protosim_ms -sEXPORTED_RUNTIME_METHODS=FS,callMain \
  -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=worker,node -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=134217728 \
  -sSTACK_SIZE=524288 -sEXIT_RUNTIME=0

MODULE = avr
ifeq ($(BRAMBLE),1)
MODULE = rp2
LINK += -sINITIAL_MEMORY=33554432
# Reuse the synchronous dual-core adapter used on Windows. The desktop
# transport and Bramble's separate host services have no browser endpoints.
OMIT = corepool cyw43 gdb netbridge spi_flash tapif vnet w5500 wire
RP = $(filter-out $(addprefix build/bramble/,$(addsuffix .o,$(OMIT))),$(BRAMBLE_OBJS))
RPOBJ = $(RP:build/bramble/%.o=$(OUT)/rp/%.o) $(addprefix $(OUT)/,backend_bramble.o bramble_peripherals.o bramble_win32.o bramble_pwm.o)
ifeq ($(BUS),1)
RPOBJ += $(OUT)/bus_rp.o
endif

$(RPOBJ): build/bramble/include/emulator.h web/engine/Makefile Makefile
$(OUT)/bramble_%.o: src/bramble_%.c
	emcc $(BRAMBLE_CFLAGS) -c $< -o $@
$(OUT)/backend_bramble.o: src/backend_bramble.c
	emcc $(BRAMBLE_CFLAGS) -Iinclude -DPROTOSIM_BRAMBLE -c $< -o $@
$(OUT)/bus_rp.o: src/circuit/bus_rp.c
	emcc $(BRAMBLE_CFLAGS) -Iinclude -Ibuild/circuit $(JSON_CFLAGS) -c $< -o $@
$(OUT)/rp/uart.o: BRAMBLE_CFLAGS += -Duart_write32=bramble_uart_write32_hw -Duart_read32=bramble_uart_read32_hw
$(OUT)/rp/cpu.o: BRAMBLE_CFLAGS += -Dspinlock_release=bramble_spinlock_release_hw
$(OUT)/rp/membus.o: BRAMBLE_CFLAGS += -Dclocks_read32=sim_clocks_read32 -Dclocks_write32=sim_clocks_write32 \
    -Dpwm_read32=sim_pwm_read32 -Dpwm_write32=sim_pwm_write32 \
    -Drp2350_periph_read32=sim_rp2350_read32 -Drp2350_periph_write32=sim_rp2350_write32
$(ADAPTED_OBJS:build/bramble/%.o=$(OUT)/rp/%.o): $(OUT)/rp/%.o: $(BRAMBLE_DIR)/src/%.c scripts/prepare-bramble.py $(wildcard src/bramble_*.h)
	$(PYTHON) scripts/prepare-bramble.py $< $(@:.o=.c)
	emcc $(BRAMBLE_CFLAGS) -I$(BRAMBLE_DIR)/src -Isrc -c $(@:.o=.c) -o $@
$(OUT)/rp/thumb32.o: src/bramble_thumb32.c src/bramble_exclusive.h $(BRAMBLE_DIR)/src/thumb32.c
	emcc $(BRAMBLE_CFLAGS) -I$(BRAMBLE_DIR)/src -c $< -o $@
$(OUT)/rp/devtools.o: $(BRAMBLE_DIR)/src/devtools.c
	# Match the pinned implementation's return type. Wasm checks the function signature.
	sed 's/^extern void uart_rx_push(/extern int uart_rx_push(/;s/%31\[\^:\]:%lu:%x/%31[^:]:%" SCNu64 ":%x/' $< > $(@:.o=.c)
	emcc $(BRAMBLE_CFLAGS) -c $(@:.o=.c) -o $@
$(OUT)/rp/%.o: $(BRAMBLE_DIR)/src/%.c
	emcc $(BRAMBLE_CFLAGS) -c $< -o $@
$(RPOBJ): | web-dirs
endif

.PHONY: web-dirs web-engine
web-dirs:
	mkdir -p $(OUT)/rp/rp2350_arm $(OUT)/rp/rp2350_rv
web-engine: build/circuit/yyjson.c build/circuit/yyjson.h $(RPOBJ) | web-dirs
	$(PYTHON) scripts/build-info.py
	emcc $(FLAGS) $(ENGINE) $(RPOBJ) $(LINK) -o $(OUT)/$(MODULE).mjs

.PHONY: web-editor
web-editor: build/circuit/yyjson.c build/circuit/yyjson.h | web-dirs
	emcc -Oz -Iinclude -Isrc/circuit -Ibuild/circuit $(JSON_CFLAGS) \
	  web/engine/editor.c src/circuit/edit_core.c src/circuit/terminal.c src/circuit/document.c build/circuit/yyjson.c \
	  --no-entry -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web,worker,node -sFILESYSTEM=0 \
	  -sEXPORTED_FUNCTIONS=_malloc,_free -sEXPORTED_RUNTIME_METHODS=UTF8ToString,HEAPU8,HEAPF64 \
	  -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=134217728 -sSTACK_SIZE=524288 -o $(OUT)/editor.mjs
	cp web/engine/api.mjs $(OUT)/api.mjs

# Reuse the desktop view, its SDL event handlers and its trace parser.
WORKBENCH_DEPS ?= build/workbench
GRAPHICS = $(WORKBENCH_DEPS)/install
FONTS = $(WORKBENCH_DEPS)/dejavu-fonts-ttf-2.37/ttf
.PHONY: web-workbench
web-workbench: build/circuit/yyjson.c build/circuit/yyjson.h | web-dirs
	$(PYTHON) scripts/circuit-deps.py clay.h
	WORKBENCH_DEPS="$(WORKBENCH_DEPS)" bash web/engine/workbench.sh
	emcc -Oz -std=gnu11 -Iinclude -Isrc/circuit -idirafter build/circuit $(JSON_CFLAGS) \
	  -I$(GRAPHICS)/include/cairo -I$(GRAPHICS)/include/pixman-1 -sUSE_FREETYPE=1 -sUSE_ZLIB=1 -sUSE_SDL=3 \
	  web/engine/workbench.c src/circuit/terminal.c src/circuit/document.c src/circuit/record.c \
	  src/circuit/view.c src/circuit/editor.c src/circuit/edit_core.c build/circuit/yyjson.c \
	  $(GRAPHICS)/lib/libcairo.a $(GRAPHICS)/lib/libpixman-1.a \
	  $(foreach face,DejaVuSans DejaVuSans-Bold DejaVuSansMono,--embed-file $(FONTS)/$(face).ttf@/$(face).ttf) \
	  --no-entry -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web \
	  -sEXPORTED_FUNCTIONS=_malloc,_free -sEXPORTED_RUNTIME_METHODS=UTF8ToString,HEAPU8 \
	  -sINITIAL_MEMORY=33554432 -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=201326592 \
	  -sSTACK_SIZE=1048576 -sABORTING_MALLOC=0 -o $(OUT)/workbench.mjs

# Host compiler and standalone Emscripten editor, no SDL needed.
.PHONY: check-web-edits
check-web-edits: build/circuit/yyjson.c build/circuit/yyjson.h | web-dirs
	$(CC) -std=gnu11 -Wall -O2 -Iinclude -Isrc/circuit -Ibuild/circuit $(JSON_CFLAGS) \
	  tests/test_circuit_edits.c src/circuit/edit_core.c src/circuit/document.c build/circuit/yyjson.c \
	  -lm -o $(OUT)/test-edits
	node web/engine/compare.mjs
