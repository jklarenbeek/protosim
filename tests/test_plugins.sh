#!/bin/bash
# =============================================================================
# test_plugins.sh — the plugin loader, the avr-gcc toolchain plugin and
#                   building firmware from source
#
# Run from the repo root after make (or make PLUGINS=1). Needs gcc and
# avr-gcc; arduino-cli is replaced by a fake one.
#   tests/test_plugins.sh
# =============================================================================
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SIM="$ROOT/bin/protosim"
PLUGINS="$ROOT/bin/plugins"
DEMO="$ROOT/examples/demo"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
PASS=0; FAIL=0
export TMPDIR="$TMP/tmp"; mkdir -p "$TMPDIR"

header() { printf '\n=== %s ===\n' "$1"; }
pass()   { printf '  [PASS] %s\n' "$1"; PASS=$((PASS + 1)); }
fail()   { printf '  [FAIL] %s\n' "$1"; FAIL=$((FAIL + 1)); }
is()     { if [ "$2" = "$3" ]; then pass "$1"; else fail "$1  [got: $2] [expected: $3]"; fi; }
# has <file> <label> <text>: the file contains the text
has()    { if grep -qF -- "$3" "$1"; then pass "$2"; else fail "$2  [expected: $3]"; sed 's/^/    | /' "$1" | head -8; fi; }
hasnt()  { if grep -qF -- "$3" "$1"; then fail "$2  [unexpected: $3]"; else pass "$2"; fi; }
# exports <library>: its dynamic symbols, one per line
exports() { nm -D --defined-only "$1" | awk '{print $3}' | sort; }

[ -x "$SIM" ] || { echo "build protosim first"; exit 2; }
[ -f "$PLUGINS/avr-gcc.so" ] || { echo "bin/plugins/avr-gcc.so is missing"; exit 2; }
command -v avr-gcc >/dev/null || { echo "needs avr-gcc"; exit 2; }
make -s -C "$DEMO" || exit 2

header "1. Every plugin exports exactly protosim_plugin_v1"
for lib in "$PLUGINS"/*.so; do
  is "$(basename "$lib") exports one symbol" "$(exports "$lib" | tr '\n' ' ')" "protosim_plugin_v1 "
done
if [ -f "$PLUGINS/simavr.so" ]; then
  # PLUGINS=1: the executable holds no emulator code.
  is "protosim has no simavr code" "$(nm "$SIM" | grep -c ' avr_run')" "0"
  is "protosim has no Bramble code" "$(nm "$SIM" | grep -c ' cpu_step')" "0"
  hasnt <(ldd "$SIM") "protosim does not link libelf" "libelf"
fi

header "2. --version names the toolchain plugin and its licence"
"$SIM" --version > "$TMP/version" 2>&1
has "$TMP/version" "the avr-gcc toolchain is listed" "toolchain avr-gcc "
has "$TMP/version" "with its path and licence" "(plugin $PLUGINS/avr-gcc.so, MIT)"
hasnt "$TMP/version" "nothing is skipped" "skipped"

header "3. A C source builds and runs like the prebuilt firmware"
"$SIM" "$DEMO/demo.elf" --run-ms 300 --uart0-out "$TMP/elf.uart" > "$TMP/elf.log" 2>&1
"$SIM" "$DEMO/demo.c" --run-ms 300 --uart0-out "$TMP/src.uart" > "$TMP/src.log" 2>&1
is "the build and run exit 0" "$?" "0"
is "the UART output matches demo.elf" "$(cmp -s "$TMP/elf.uart" "$TMP/src.uart" && echo same)" "same"
is "the UART output is not empty" "$([ -s "$TMP/src.uart" ] && echo yes)" "yes"
is "the temporary firmware is removed" "$(ls "$TMPDIR" | wc -l)" "0"

header "4. --build-only and --build-out"
"$SIM" "$DEMO/demo.c" --build-only --build-out "$TMP/demo.elf" > "$TMP/b4.log" 2>&1
is "--build-only exits 0" "$?" "0"
is "it writes an ELF" "$(head -c 4 "$TMP/demo.elf" | od -An -c | tr -d ' ')" "177ELF"
is "it does not run the firmware" "$(grep -c 'Simulation' "$TMP/b4.log")" "0"
"$SIM" "$TMP/demo.elf" --run-ms 300 --uart0-out "$TMP/b4.uart" > /dev/null 2>&1
is "the written ELF runs like demo.elf" "$(cmp -s "$TMP/elf.uart" "$TMP/b4.uart" && echo same)" "same"
"$SIM" "$DEMO/demo.c" -m atmega2560 --build-only --build-out "$TMP/mega.elf" > "$TMP/b4m.log" 2>&1
is "-m chooses the target" "$?" "0"
has <(avr-readelf -h "$TMP/mega.elf" 2>/dev/null || readelf -h "$TMP/mega.elf") "a Mega build is still AVR" "Atmel AVR"

header "5. Build errors are refused clearly"
"$SIM" "$DEMO/demo.c" --build-only > "$TMP/e1.log" 2>&1
is "--build-only without --build-out exits 1" "$?" "1"
has "$TMP/e1.log" "and says why" "--build-only needs --build-out"
"$SIM" "$DEMO/demo.c" -m rp2040 --build-only --build-out "$TMP/x.elf" > "$TMP/e2.log" 2>&1
is "a target the toolchain lacks exits 1" "$?" "1"
has "$TMP/e2.log" "and lists the targets" "it builds for: atmega328p"
printf 'int main(void) { return missing; }\n' > "$TMP/broken.c"
"$SIM" "$TMP/broken.c" --run-ms 10 > "$TMP/e3.log" 2>&1
is "a compile error exits 1" "$?" "1"
has "$TMP/e3.log" "the compiler's message is shown" "missing"
has "$TMP/e3.log" "and protosim names the file" "could not build $TMP/broken.c"
"$SIM" "$DEMO/demo.elf" --build-out "$TMP/y.elf" --run-ms 10 > "$TMP/e4.log" 2>&1
is "--build-out with firmware, not a source, exits 1" "$?" "1"
is "the temporary folder is empty again" "$(ls "$TMPDIR" | wc -l)" "0"

header "6. An Arduino sketch goes through arduino-cli"
cat > "$TMP/arduino-cli" <<EOF
#!/bin/sh
echo "\$*" >> "$TMP/cli.args"
case "\$1" in
  version) echo "arduino-cli  Version: 9.8.7 Commit: test" ;;
  compile) # compile --fqbn <fqbn> --output-dir <out> <sketch folder>
    sketch="\$6"; [ -f "\$sketch/\$(basename "\$sketch").ino" ] || exit 3
    mkdir -p "\$5" && cp "$DEMO/demo.elf" "\$5/\$(basename "\$sketch").ino.elf" ;;
esac
EOF
chmod +x "$TMP/arduino-cli"
printf 'void setup() {}\nvoid loop() {}\n' > "$TMP/My Sketch-1.ino"
ARDUINO_CLI="$TMP/arduino-cli" "$SIM" --version > "$TMP/i0.log" 2>&1
has "$TMP/i0.log" "--version names the arduino-cli version" ".ino through arduino-cli 9.8.7"
ARDUINO_CLI="$TMP/arduino-cli" "$SIM" "$TMP/My Sketch-1.ino" --run-ms 300 --uart0-out "$TMP/ino.uart" > "$TMP/i1.log" 2>&1
is "the sketch builds and runs" "$?" "0"
is "it runs the ELF arduino-cli made" "$(cmp -s "$TMP/elf.uart" "$TMP/ino.uart" && echo same)" "same"
has "$TMP/cli.args" "the Uno board is used for atmega328p" "compile --fqbn arduino:avr:uno"
has "$TMP/cli.args" "the sketch folder has a safe name" "/My_Sketch_1"
ARDUINO_CLI="$TMP/arduino-cli" "$SIM" "$TMP/My Sketch-1.ino" -m atmega2560 --build-only --build-out "$TMP/m.elf" > /dev/null 2>&1
has "$TMP/cli.args" "-m atmega2560 picks the Mega" "arduino:avr:mega:cpu=atmega2560"
ARDUINO_CLI="$TMP/arduino-cli" "$SIM" "$TMP/My Sketch-1.ino" -m attiny85 --build-only --build-out "$TMP/t.elf" > "$TMP/i2.log" 2>&1
is "a part without an Arduino board exits 1" "$?" "1"
has "$TMP/i2.log" "and suggests a C file" "no board for attiny85"
ARDUINO_CLI="$TMP/arduino-cli" "$SIM" "$TMP/My Sketch-1.ino" -f 8000000 --build-only --build-out "$TMP/f.elf" > "$TMP/i3.log" 2>&1
is "another clock for a sketch exits 1" "$?" "1"
is "the sketch's temporary folder is removed" "$(ls "$TMPDIR" | wc -l)" "0"

header "7. The loader refuses bad plugins and keeps running"
cat > "$TMP/fake.c" <<'EOF'
#include <stdio.h>
#include "protosim_plugin.h"
#ifndef NAME
#define NAME "fake"
#endif
#ifndef MAGIC
#define MAGIC PROTOSIM_PLUGIN_MAGIC
#endif
#ifndef ABI
#define ABI PROTOSIM_PLUGIN_ABI
#endif
#ifndef SIZE
#define SIZE sizeof(protosim_plugin_t)
#endif
#ifndef SYMBOL
#define SYMBOL protosim_plugin_v1
#endif
static const char *const ext[] = {".fake", NULL};
static const char *const targets[] = {"atmega328p", NULL};
static const char *describe(void) { return "copies " ELF; }
/* "builds" by copying the demo firmware */
static int build(const char *const *sources, int count, const char *target, uint32_t hz, const char *out) {
  FILE *in = fopen(ELF, "rb"), *to = fopen(out, "wb");
  int c;
  if (!in || !to) return 1;
  while ((c = fgetc(in)) != EOF) fputc(c, to);
  fclose(in);
  return fclose(to) != 0 || count != 1 || hz != 16000000 || !target;
}
static const protosim_toolchain_t toolchain = {PROTOSIM_TOOLCHAIN_ABI, sizeof(protosim_toolchain_t), ext, targets, describe, build};
static const protosim_toolchain_t *get(const protosim_host_t *host) { return host && host->abi == PROTOSIM_HOST_ABI ? &toolchain : NULL; }
static const protosim_plugin_t plugin = {MAGIC, ABI, SIZE, NAME, "test", "MIT", NULL, NULL, get};
PROTOSIM_PLUGIN_EXPORT const protosim_plugin_t *SYMBOL(void) { return &plugin; }
EOF
mkdir -p "$TMP/good" "$TMP/bad"
cc_plugin() { gcc -shared -fPIC -Wall -Werror -I"$ROOT/include" -DELF="\"$DEMO/demo.elf\"" "$@" "$TMP/fake.c"; }
cc_plugin -o "$TMP/good/fake.so" || fail "the fake plugin compiles"
cp "$PLUGINS/avr-gcc.so" "$TMP/bad/a-avr-gcc.so"
# A PLUGINS=1 build runs firmware only with its backend plugins.
for backend in simavr bramble; do
  [ -f "$PLUGINS/$backend.so" ] && cp "$PLUGINS/$backend.so" "$TMP/good/" && cp "$PLUGINS/$backend.so" "$TMP/bad/"
done
cc_plugin -o "$TMP/bad/b-magic.so" -DMAGIC=0x12345678
cc_plugin -o "$TMP/bad/c-abi.so" -DABI=99
cc_plugin -o "$TMP/bad/d-size.so" -DSIZE=8
cc_plugin -o "$TMP/bad/e-symbol.so" -DSYMBOL=protosim_plugin_v0
cc_plugin -o "$TMP/bad/f-duplicate.so" -DNAME='"avr-gcc"'
printf 'not a library' > "$TMP/bad/g-junk.so"
printf 'ignored' > "$TMP/bad/README"

PROTOSIM_PLUGIN_DIR="$TMP/good" "$SIM" --version > "$TMP/p1.log" 2>&1
has "$TMP/p1.log" "PROTOSIM_PLUGIN_DIR chooses the folder" "toolchain fake test: copies"
hasnt "$TMP/p1.log" "and replaces the default folder" "avr-gcc.so"
touch "$TMP/demo.fake"
PROTOSIM_PLUGIN_DIR="$TMP/good" "$SIM" "$TMP/demo.fake" --run-ms 300 --uart0-out "$TMP/fake.uart" > "$TMP/p2.log" 2>&1
is "an outside toolchain plugin builds and runs" "$?" "0"
is "with the firmware it built" "$(cmp -s "$TMP/elf.uart" "$TMP/fake.uart" && echo same)" "same"

PROTOSIM_PLUGIN_DIR="$TMP/bad" "$SIM" "$DEMO/demo.elf" --run-ms 300 --uart0-out "$TMP/bad.uart" > "$TMP/p3.log" 2>&1
is "protosim still runs firmware" "$?" "0"
has "$TMP/p3.log" "a wrong magic is refused" "b-magic.so skipped: not a protosim plugin"
has "$TMP/p3.log" "another ABI is refused" "c-abi.so skipped: plugin ABI 99, this protosim has 1"
has "$TMP/p3.log" "a short descriptor is refused" "d-size.so skipped: descriptor too small"
has "$TMP/p3.log" "a library without the symbol is refused" "e-symbol.so skipped: no protosim_plugin_v1"
has "$TMP/p3.log" "a second plugin of one name is refused" "f-duplicate.so skipped: avr-gcc is already $TMP/bad/a-avr-gcc.so"
has "$TMP/p3.log" "a file that is no library is refused" "g-junk.so skipped:"
hasnt "$TMP/p3.log" "other files are not opened" "README"
PROTOSIM_PLUGIN_DIR="$TMP/bad" "$SIM" --version 2>/dev/null > "$TMP/p4.log"
has "$TMP/p4.log" "the first avr-gcc plugin stays loaded" "(plugin $TMP/bad/a-avr-gcc.so, MIT)"

PROTOSIM_PLUGIN_DIR="relative/plugins" "$SIM" --version > "$TMP/p5.log" 2>&1
has "$TMP/p5.log" "a relative PROTOSIM_PLUGIN_DIR is refused" "must be an absolute path"
PROTOSIM_PLUGIN_DIR="$TMP/none" "$SIM" "$DEMO/demo.c" --run-ms 10 > "$TMP/p6.log" 2>&1
is "without a toolchain a source file exits 1" "$?" "1"
has "$TMP/p6.log" "and says a toolchain plugin is missing" "no toolchain plugin builds $DEMO/demo.c (plugins folder: $TMP/none)"

header "8. An installed protosim finds lib/protosim/plugins"
mkdir -p "$TMP/prefix/bin" "$TMP/prefix/lib/protosim/plugins"
cp "$SIM" "$TMP/prefix/bin/"
cp "$PLUGINS"/*.so "$TMP/prefix/lib/protosim/plugins/"
"$TMP/prefix/bin/protosim" --version > "$TMP/i.log" 2>&1
has "$TMP/i.log" "the toolchain loads from lib/protosim/plugins" "(plugin $TMP/prefix/lib/protosim/plugins/avr-gcc.so, MIT)"
"$TMP/prefix/bin/protosim" "$DEMO/demo.elf" --run-ms 300 --uart0-out "$TMP/prefix.uart" > /dev/null 2>&1
is "and the installed copy runs firmware" "$(cmp -s "$TMP/elf.uart" "$TMP/prefix.uart" && echo same)" "same"

printf '\n%d passed, %d failed\n' "$PASS" "$FAIL"
[ "$FAIL" -eq 0 ]
