#!/usr/bin/env bash
# Build the examples from the same revisions as the published documentation.
set -euo pipefail
: "${PICO_SDK_PATH:?Set PICO_SDK_PATH to Pico SDK 2.2.0}"
make -C examples -j4
mkdir -p build/circuit
for example in feedback bus; do
  avr-gcc -mmcu=atmega328p -Os "examples/circuits/$example.c" -o "build/circuit/$example.elf"
done
bash examples/rp2/build.sh
python3 libraries/protoduino/tools/circuit_examples.py --build
