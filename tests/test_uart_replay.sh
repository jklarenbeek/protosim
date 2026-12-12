#!/usr/bin/env bash
# Run after make. The echo fixture deliberately enables RX late.
set -euo pipefail
cd "$(dirname "$0")/.."
sim="${PROTOSIM:-bin/protosim}"
tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT

avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -Os -x c -o "$tmp/echo.elf" - <<'EOF'
#include <avr/io.h>
#include <util/delay.h>
int main(void) {
  _delay_ms(5);
  UBRR0L = 8; /* about 111 kbaud */
  UCSR0B = _BV(RXEN0) | _BV(TXEN0);
  for (;;) {
    while (!(UCSR0A & _BV(RXC0))) {}
    unsigned char c = UDR0;
    while (!(UCSR0A & _BV(UDRE0))) {}
    UDR0 = c;
  }
}
EOF

run() {
  "$sim" "$tmp/echo.elf" -m atmega328p --warp --run-ms 250 "$@" > "$tmp/log" 2>&1
}
refuse() {
  if run "$@"; then echo "unexpected success: $*" >&2; exit 1; fi
}
trap 'cat "$tmp/log" >&2' ERR

"$sim" --help >"$tmp/log" 2>&1
grep -q -- '--uart0-in-file' "$tmp/log"
printf 'a\0b\xffé😀abaababac' > "$tmp/data"
run --uart0-in-file "$tmp/data" --uart0-baud 115200 --uart0-out "$tmp/out" \
    --exit-on-uart ababac --run-ms 12
cmp "$tmp/data" "$tmp/out"
echo 'PASS late RX, binary input, overlapping match and baud pacing'

# The same source cannot finish by the deadline at 9600.
refuse --uart0-in-file "$tmp/data" --uart0-baud 9600 --exit-on-uart ababac --run-ms 12
grep -q 'condition not met' "$tmp/log"
refuse --uart0-in-file "$tmp/data" --exit-on-uart abX --max-steps 200 \
    --profile --profile-out "$tmp/profile"
test -s "$tmp/profile"
printf 'ab\0cd' > "$tmp/zero"
refuse --uart0-in-file "$tmp/zero" --exit-on-uart abcd --run-ms 15
echo 'PASS unmet assertions fail after time or step limits and still write reports'

# Offer data faster than the receiver can drain its FIFO. Both XOFF and
# matching a pattern longer than the old 511-byte history are exercised.
printf -v marker '%0600dEND' 0
printf 'prefix%s' "$marker" > "$tmp/long"
run --uart0-in-file "$tmp/long" --uart0-baud 500000 --exit-on-uart "$marker" --uart0-out "$tmp/out"
cmp "$tmp/long" "$tmp/out"
run --uart0-in hello --uart0-out "$tmp/out" --exit-on-uart hello
test "$(cat "$tmp/out")" = hello
echo 'PASS FIFO backpressure, long markers and literal input'

# A reset while the first byte is still pending must neither drop it nor
# rewind the file. The firmware does not enable RX until 5 ms after reset.
run --uart0-in-file "$tmp/data" --reset-at 3:pin --uart0-out "$tmp/out" --exit-on-uart ababac
cmp "$tmp/data" "$tmp/out"
echo 'PASS pending input survives reset'

refuse --uart0-in foo --uart0-in-file "$tmp/data"
refuse --uart0-in-file "$tmp/missing"
refuse --uart0-out "$tmp/missing/file"
refuse --uart0-in-file
refuse --exit-on-uart ''
refuse --uart0-baud 9600
for bad in 0 -12 12x 1.5 4294967296 999999999; do
  refuse --uart0-in foo --uart0-baud "$bad"
done
ln "$tmp/data" "$tmp/alias"
refuse --uart0-in-file "$tmp/data" --uart0-out "$tmp/alias"
cmp "$tmp/data" "$tmp/out"
if [[ -c /dev/full ]]; then refuse --uart0-in ok --uart0-out /dev/full --exit-on-uart ok; fi
echo 'PASS invalid options, input alias and capture errors'

# Branch beyond the part's flash. simavr reports cpu_Crashed.
avr-gcc -mmcu=atmega328p -Os -x c -o "$tmp/crash.elf" - <<'EOF'
int main(void) { __asm__ volatile ("jmp 0x9000"); }
EOF
if "$sim" "$tmp/crash.elf" -m atmega328p --warp --uart0-out "$tmp/out" \
    --max-steps 1000 > "$tmp/log" 2>&1; then exit 1; fi
grep -q 'cpu_crashed' "$tmp/log"
echo 'PASS crash exits unsuccessfully'
