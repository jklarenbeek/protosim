#include "bus.h"
#include "sim_avr.h"
#include "avr_twi.h"
#include "avr_spi.h"
#include "avr_uart.h"

extern avr_t *avr;

static void exchange(avr_irq_t *irq, uint32_t value, void *context) {
  cs_peer *p = context;
  avr_raise_irq(p->reply, cs_spi_transfer(p, (uint8_t)value));
}

static void transaction(avr_irq_t *irq, uint32_t value, void *context) {
  cs_peer *p = context;
  avr_twi_msg_irq_t event = {.u.v = value};
  avr_twi_msg_t m = event.u.twi;
  if (m.msg & TWI_COND_STOP) p->selected = false;
  if (m.msg & TWI_COND_START) {
    p->selected = (m.addr >> 1) == p->device->address;
    if (!p->selected) return;
    cs_memory_start(p);
    avr_raise_irq(p->reply, avr_twi_irq_msg(TWI_COND_ACK, m.addr, 1));
  } else if (p->selected && (m.msg & TWI_COND_WRITE)) {
    cs_memory_write(p, m.data);
    avr_raise_irq(p->reply, avr_twi_irq_msg(TWI_COND_ACK, m.addr, 1));
  } else if (p->selected && (m.msg & TWI_COND_READ)) {
    avr_raise_irq(p->reply, avr_twi_irq_msg(TWI_COND_READ, m.addr, cs_memory_read(p)));
  }
}

bool cs_avr_device(cs_peer *p) {
  if (p->device->kind == CS_UART_ECHO) {
    return avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_OUTPUT) &&
           avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_INPUT);
  }
  bool spi = p->device->kind == CS_SPI_LOOP;
  int port = p->device->port;
  /* Single-controller parts use numeric zero. Numbered SPI instances
     in simavr also use the ASCII form of the port. */
  uint32_t base = spi ? AVR_IOCTL_SPI_GETIRQ(port) : AVR_IOCTL_TWI_GETIRQ(port);
  if (!avr_io_getirq(avr, base, 0)) {
    base = spi ? AVR_IOCTL_SPI_GETIRQ('0' + port) : AVR_IOCTL_TWI_GETIRQ('0' + port);
  }
  avr_irq_t *tx = avr_io_getirq(avr, base, spi ? SPI_IRQ_OUTPUT : TWI_IRQ_OUTPUT);
  p->reply = avr_io_getirq(avr, base, spi ? SPI_IRQ_INPUT : TWI_IRQ_INPUT);
  if (!tx || !p->reply) return false;
  avr_irq_register_notify(tx, spi ? exchange : transaction, p);
  return true;
}
