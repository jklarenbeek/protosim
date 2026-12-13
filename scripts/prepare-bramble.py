"""Adapt Bramble's interrupt and exclusive monitor paths in build/bramble.

The pinned NVIC already selects among 52 external lines. Keep its normal
priority, masking, exception and timing paths, including tail-chaining.
Fail the build if a submodule update changes any of these sites.
"""
from pathlib import Path
import sys


def adapt(source):
    text = source.read_text(encoding="utf-8")

    def replace(old, new, count=1):
        nonlocal text
        if text.count(old) != count:
            raise SystemExit(f"{source}: review the RP2350 adapter for {old!r}")
        text = text.replace(old, new)

    if source.name != "membus.c":
        replace('#include "nvic.h"', '#include "nvic.h"\n#include "bramble_irqs.h"')
    if source.name in ("cpu.c", "membus.c"):
        replace('#include "emulator.h"', '#include "emulator.h"\n#include "bramble_exclusive.h"')
    if source.name == "cpu.c":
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
        # Observe the actual SRAM writes, including ordinary STR stores.
        # The bus has already translated aliases and selected the RAM.
        for store, width, count in (("get_ram()[addr - active_ram_base] = val;", 1, 1),
                                    ("memcpy(&get_ram()[offset], &val, 2);", 2, 1),
                                    ("memcpy(&get_ram()[offset], &val, 4);", 4, 2)):
            replace(store, store + f"\n        if (membus_rp2350_mode) sim_exclusive_write(addr, {width});", count)
        text += "\nuint32_t sim_sram_address(uint32_t addr) { return sram_alias_translate(addr); }\n"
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
    elif source.name == "nvic.c":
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
    (Path("build/bramble") / src.name).write_text(adapt(src), encoding="utf-8")
