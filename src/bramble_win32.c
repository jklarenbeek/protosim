/* Link the Bramble CPU and peripherals without its Unix-only host
   services. Protosim always schedules both cores in its own step loop.
   It has no Bramble GDB server, inter-instance wires or network devices. */
#include "emulator.h"
#include "corepool.h"
#include "cyw43.h"
#include "gdb.h"
#include "netbridge.h"
#include "vnet.h"
#include "wire.h"

/* There are no host threads to start or signal. The guest event register
   still matters: SEV wakes a core waiting in WFE, but not one in WFI. */
void corepool_start_core_thread(int core_id) {}
void corepool_wake_cores(void) {}
void corepool_signal_event(int core_id) {
  if ((unsigned)core_id >= NUM_CORES) return;
  cores[core_id].event_pending = 1;
  if (cores[core_id].is_wfe) cores[core_id].is_wfi = 0;
}

gdb_state_t gdb;
int gdb_check_watchpoint_read(uint32_t addr, uint32_t size) { return 0; }
int gdb_check_watchpoint_write(uint32_t addr, uint32_t size) { return 0; }

int wire_uart_active(int uart_num) { return 0; }
void wire_send_uart(int uart_num, uint8_t byte) {}
int net_bridge_mirror_stdio;
int net_bridge_uart_active(int uart_num) { return 0; }
void net_bridge_uart_tx(int uart_num, uint8_t byte) {}

cyw43_state_t cyw43;
int cyw43_pio_rx_ready(void) { return 0; }
uint32_t cyw43_pio_rx_read(void) { return 0; }
int cyw43_pio_phase_is_idle(void) { return 1; }
void cyw43_pio_sm_restart(void) {}
void cyw43_pio_tx_write(uint32_t value) {}
int vnet_register_port(const char *name, vnet_port_type_t type, const uint8_t *mac,
                       vnet_rx_fn rx, void *ctx) { return -1; }
