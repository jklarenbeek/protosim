"""Adapt Bramble's SRAM, interrupts, timers, GPIO, PWM, SPI and exclusive monitor in build/bramble.

The pinned NVIC already selects among 52 external lines. Keep its normal
priority, masking, exception and timing paths, including tail-chaining.
Fail the build if a submodule update changes any of these sites.
"""
import hashlib
from pathlib import Path
import shutil
import sys


def adapt(source):
    text = source.read_text(encoding="utf-8")

    def replace(old, new, count=1):
        nonlocal text
        if text.count(old) != count:
            raise SystemExit(f"{source}: review the RP2350 adapter for {old!r}")
        text = text.replace(old, new)

    if source.name == "emulator.h":
        # ELF segments arrive before flash metadata selects the target.
        # Size only the backing store for the larger chip. RAM_SIZE and
        # RAM_TOP still describe the RP2040 map and boot checks.
        replace("uint8_t ram[RAM_SIZE];", "uint8_t ram[RAM_SIZE_RP2350];")
        return text

    if source.name in ("gpio.c", "membus.c"):
        replace('#include "gpio.h"', '#include "bramble_gpio.h"')
    else:
        replace('#include "nvic.h"', '#include "nvic.h"\n#include "bramble_irqs.h"')
    if source.name in ("cpu.c", "membus.c"):
        replace('#include "emulator.h"', '#include "emulator.h"\n#include "bramble_exclusive.h"')
    if source.name == "cpu.c":
        # Awake instructions and sleeping cores advance the same timers.
        replace('#include "timer.h"', '#include "bramble_timers.h"')
        replace("timer_tick(us);\n            rtc_tick(us);", "sim_tick_timers(us);")
        # Clear the local reservation on entry and return, even when a
        # tail-chained handler leaves the exception depth unchanged.
        stack = "uint32_t *exception_stack = cores[ac].exception_stack;"
        replace(stack, "sim_exclusive_clear(ac);\n    " + stack, 2)
        reset = "void cpu_reset_core(int core_id) {\n    if (core_id >= NUM_CORES) return;"
        replace(reset, reset + "\n    sim_exclusive_clear(core_id);")
        launch = "void sio_set_core1_reset(int assert_reset) {"
        replace(launch, launch + "\n    sim_exclusive_clear(CORE1);")

        replace("int any_pending = (ns->pending & ns->enable)",
                "uint64_t any_pending = (ns->pending & ns->enable)")
        replace("ns->priority[pending_irq] & 0xC0", "ns->priority[pending_irq]", 3)
        for limit, count in (("active_pri", 3), ("our_pri", 2), ("return_pri", 3)):
            replace(f" < {limit})", f" < sim_irq_limit(ac, {limit}))", count)

        # Entry, late arrival, tail-chain and return. Even the complement
        # of a low-bank bit must be 64-bit to preserve active high IRQs.
        for vector, count in (("vector_num", 3), ("late_vector", 1),
                              ("cur_vec", 1), ("tail_vector", 1)):
            irq = f"({vector} - 16)"
            replace(f"{irq} < 32", f"{irq} < NUM_EXTERNAL_IRQS_MAX", count)
            replace(f"1u << {irq}", f"UINT64_C(1) << {irq}", count)

        # The M33 IPSR is nine bits. IRQs 48..51 use vectors 64..67.
        for vector in ("vector_num", "late_vector", "tail_vector"):
            replace(f"(cpu.xpsr & ~0x3F) | ({vector} & 0x3F)",
                    f"(cpu.xpsr & ~0x1FFu) | ({vector} & 0x1FFu)")
    elif source.name == "membus.c":
        # Decode the low words before the existing high-bank dispatch.
        # A folded offset may itself look like a high-bank register.
        for signature, action in (
                ("void sio_write32(uint32_t offset, uint32_t val)", "{ gpio_write32(low, val); return; }"),
                ("uint32_t sio_read32(uint32_t offset)", "return gpio_read32(low);")):
            start = "static " + signature + " {"
            replace(start, start + """
    uint32_t low = membus_rp2350_mode ? sim_gpio_low_address(offset) : 0;
    if (low) """ + action)
        replace("membus_rp2350_mode ? (gpio_hi_out & gpio_hi_oe)", "membus_rp2350_mode ? sim_gpio_hi_levels()")

        # Observe the actual SRAM writes, including ordinary STR stores.
        # The bus has already translated aliases and selected the RAM.
        for store, width, count in (("get_ram()[addr - active_ram_base] = val;", 1, 1),
                                    ("memcpy(&get_ram()[offset], &val, 2);", 2, 1),
                                    ("memcpy(&get_ram()[offset], &val, 4);", 4, 2)):
            replace(store, store + f"\n        if (membus_rp2350_mode) sim_exclusive_write(addr, {width});", count)
        text += "\nuint32_t sim_sram_address(uint32_t addr) { return sram_alias_translate(addr); }\n"
    elif source.name == "gpio.c":
        # The bus already accepts the RP2350 aliases. Decode them against
        # the same base and span so SDK writes to PROC0_INTE actually land.
        replace("IO_BANK0_BASE + REG_ALIAS_", "gpio_io_bank0_base() + REG_ALIAS_", 12)
        replace("_BITS + 0x200)", "_BITS + gpio_io_bank0_span())", 6)

        # The pinned detector scans 48 pins with a 32-bit shift. Check the
        # full LF-normalized block being replaced, including both helpers.
        detector = text[text.find("/*\n * Detect GPIO edge/level events"):
                        text.find("/* Read from GPIO register space */")]
        expected = "cd850b3a7aa654bd885442233f07aa92f451d4e7d573227c6ec45ba3038f6ee4"
        if hashlib.sha256(detector.encode()).hexdigest() != expected:
            raise SystemExit(f"{source}: review the GPIO event detector")
        replace(detector, """static void gpio_detect_events(uint64_t old_pins) {
    sim_gpio_record_changes(old_pins);
    gpio_check_irq();
}

""")
        replace("uint32_t old_pins = gpio_effective_pins();", "uint64_t old_pins = sim_gpio_levels();", 3)
        replace("gpio_detect_events(old_pins, gpio_effective_pins());", "gpio_detect_events(old_pins);", 3)
        # At reset every user pin is low. Only edge bits are write-one-to-clear.
        reset = "gpio_state.pins[i].ctrl = GPIO_FUNC_NULL;"
        replace(reset, reset + "\n            gpio_state.intr[i / 8] |= 1u << ((i & 7) * 4);")
        replace("gpio_state.intr[offset] &= ~val;", "gpio_state.intr[offset] &= ~(val & 0xccccccccu);")
        replace("gpio_state_t gpio_state;", """gpio_state_t gpio_state;
uint32_t sim_gpio_hi_in;
uint64_t sim_gpio_pwm_mask, sim_gpio_pwm_out;""")
        replace("void gpio_reset(void) {", """void gpio_reset(void) {
    sim_gpio_pwm_mask = sim_gpio_pwm_out = 0;
    gpio_hi_out = gpio_hi_oe = sim_gpio_hi_in = 0;""")
        replace("""return (gpio_state.gpio_out & gpio_state.gpio_oe) |
                       (gpio_state.gpio_in & ~gpio_state.gpio_oe);""", "return (uint32_t)sim_gpio_levels();")
        replace("gpio_state.pins[pin].ctrl = val & 0x1F;", """uint64_t before = sim_gpio_levels();
                uint64_t bit = UINT64_C(1) << pin;
                if ((val & 0x1F) == GPIO_FUNC_PWM) sim_gpio_pwm_mask |= bit;
                else sim_gpio_pwm_mask &= ~bit;
                if (before != sim_gpio_levels()) gpio_detect_events(before);
                gpio_state.pins[pin].ctrl = val & 0x1F;""")
        replace("""    if (value) {
        gpio_state.gpio_in |= (1u << pin);
    } else {
        gpio_state.gpio_in &= ~(1u << pin);
    }""", """    uint32_t *input = pin < 32 ? &gpio_state.gpio_in : &sim_gpio_hi_in;
    uint32_t bit = 1u << (pin & 31);
    if (value) *input |= bit;
    else *input &= ~bit;""")
        replace("void gpio_hi_write32(", "static void gpio_hi_write_latch(")
        text += """
void gpio_hi_write32(uint32_t offset, uint32_t val) {
    uint64_t old_pins = sim_gpio_levels();
    gpio_hi_write_latch(offset, val);
    gpio_detect_events(old_pins);
}

void sim_gpio_drive_pwm(uint64_t outputs) {
    uint64_t before = sim_gpio_levels();
    sim_gpio_pwm_out = outputs;
    if (before != sim_gpio_levels()) gpio_detect_events(before);
}
"""
    elif source.name == "pwm.c":
        # Keep the register decoder. The timed model signals each output
        # after a register change or wrap. Force bypasses the enable mask.
        for line in (0, 1):
            replace(f"return (pwm_state.intr | pwm_state.intf[{line}]) & pwm_state.inte[{line}];",
                    f"return (pwm_state.intr & pwm_state.inte[{line}]) | pwm_state.intf[{line}];")
        replace("""
    /* Signal NVIC if any masked interrupt is active on either output. On
     * RP2350 the two outputs are distinct vectors, so each is raised
     * separately. */
    if ((pwm_state.intr | pwm_state.intf[0]) & pwm_state.inte[0])
        nvic_signal_irq(IRQ_PWM_IRQ_WRAP);
    if (membus_rp2350_mode &&
        (pwm_state.intr | pwm_state.intf[1]) & pwm_state.inte[1])
        nvic_signal_irq(IRQ_PWM_IRQ_WRAP);   /* nvic_irq_number() maps this */
""", "")
    elif source.name == "instructions.c":
        replace("val = cpu.xpsr & 0x3F;", "val = cpu.xpsr & 0x1FFu;")
        replace("val = m33_basepri;", "val = sim_basepri[get_active_core()];")
        replace("""if (sysm == 0x12) {
                /* BASEPRI_MAX: only increase the threshold */
                if ((val & 0xFF) > m33_basepri || m33_basepri == 0)
                    m33_basepri = val & 0xFF;
            } else {
                m33_basepri = val & 0xFF;
            }""", "sim_write_basepri(val, sysm == 0x12);")
    elif source.name == "rp2350_periph.c":
        # TIMER1 has its own four vectors. Routing its alarms through
        # RP2040's IRQ_TIMER_IRQ_0 would signal TIMER0 on the M33.
        replace("""        if (mask) {
            uint32_t line = (uint32_t)__builtin_ctz(mask);
            nvic_signal_irq(IRQ_TIMER_IRQ_0 + line);
        }""", """        while (mask) {
            uint32_t line = (uint32_t)__builtin_ctz(mask);
            sim_nvic_signal_vector(RP2350_IRQ_TIMER1_0 + line);
            mask &= mask - 1;
        }""")
    elif source.name == "spi.c":
        # PL022 SSPCR1.LBM feeds the configured word back internally.
        # Keep the normal FIFO and interrupt path, bypass external devices.
        replace("if (s->tx_count == 0) return;", """int loopback = (s->cr1 & 1u) != 0;
    if (s->tx_count == 0) return;""")
        replace("if (enabled) spi_drive_cs", "if (enabled && !loopback) spi_drive_cs", 2)
        replace("if (s->device.xfer) {", """if (loopback) {
            unsigned bits = (s->cr0 & 15u) + 1u;
            miso = mosi & ((1u << bits) - 1u);
        } else if (s->device.xfer) {""")
    elif source.name == "nvic.c":
        replace("    irq = nvic_irq_number(irq);", """    sim_nvic_signal_vector(nvic_irq_number(irq));
}

void sim_nvic_signal_vector(uint32_t irq) {""")
        # Both IPR write paths, and the system handlers sharing SHPR2/3.
        replace("= priority & 0xC0;", "= priority & SIM_IRQ_PRIORITY_MASK;")
        replace("= (val >> (i * 8)) & 0xFF;", "= (val >> (i * 8)) & SIM_IRQ_PRIORITY_MASK;")
        replace("val & 0xC0000000;", "val & (SIM_IRQ_PRIORITY_MASK << 24);")
        replace("val & 0xC0C00000;", "val & (SIM_IRQ_PRIORITY_MASK * 0x01010000u);")
        replace(" & 0xC0;", " & 0xFF;", 5)
    else:
        raise SystemExit(f"unexpected Bramble source: {source}")
    return text


if __name__ == "__main__":
    src = Path(sys.argv[1])
    dest = Path(sys.argv[2]) if len(sys.argv) > 2 else Path("build/bramble") / src.name
    text = adapt(src)
    if src.name == "emulator.h":
        # devtools.h includes "emulator.h" relative to its own directory.
        # Keep that lookup and all other Bramble headers in the same tree.
        shutil.copytree(src.parent, dest.parent, dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns("emulator.h"))
    dest.write_text(text, encoding="utf-8")
