#!/usr/bin/env bash
# A sparse image with executable code above both the old 32 KiB limit
# and the 16-bit byte address range.
set -euo pipefail
cd "$(dirname "$0")/.."
sim="${PROTOSIM:-bin/protosim}"
tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT

avr-gcc -Os -mmcu=atmega2560 -Wl,--section-start=.far=0x20000 -x assembler -o "$tmp/far.elf" - <<'EOF'
.text
.global main
main:
    call high_part
    rjmp main
.section .far,"ax",@progbits
.global high_part
.type high_part, @function
high_part:
    nop
    ret
.size high_part, .-high_part
.global alias
.set alias,high_part
.global high_end
high_end:
    nop
EOF

"$sim" "$tmp/far.elf" -m atmega2560 --warp --profile --coverage --uart0-out "$tmp/uart" \
    --max-steps 10000 --reset-at 1:pin --profile-out "$tmp/report" > "$tmp/log" 2>&1
grep -q 'pin reset' "$tmp/log"
awk '
$1 == "[COV]" && ($2 == "high_part" || $2 == "alias") && $3 == 2 && $4 == 2 { hits++ }
$1 == "[COV]" && $2 == "high_end" && $3 == 1 && $4 == 0 { tail++ }
$1 == "[COV]" && $2 == "TOTAL" && $3 < 256 { coverage++ }
$1 == "[PROF]" && ($3 == "high_part" || $3 == "alias") && $4 > 0 { profile++ }
$1 == "[PROF]" && $2 ~ /^[0-9]+$/ { pct += $5 }
END { exit !(hits == 1 && tail == 1 && coverage == 1 && profile == 1 && pct > 99 && pct < 101) }
' "$tmp/report" || { cat "$tmp/report"; exit 1; }
echo 'PASS ATmega2560 far coverage, aliases and cycle totals across reset'
