/* Browser workers use the existing circuit console. Host PTYs and
   debugger connections are deliberately unavailable in this build. */
#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>
#include "sim_avr.h"
#include "sim_gdb.h"
#include "uart_pty.h"
#include "pty_line.h"

int avr_gdb_init(avr_t *a) { return -1; }
void avr_deinit_gdb(avr_t *a) {}
int avr_gdb_processor(avr_t *a, int i) { abort(); }
void avr_gdb_handle_watchpoints(avr_t *a, uint16_t b, enum avr_gdb_watch_type c) { abort(); }
void avr_gdb_handle_break(avr_t *a) { abort(); }
int uart_pty_init(avr_t *a, uart_pty_t *b) { abort(); }
void uart_pty_stop(uart_pty_t *b) {}
void uart_pty_connect(uart_pty_t *b, char c) { abort(); }
void uart_pty_connect_irqs(uart_pty_t *b, avr_irq_t *c, avr_irq_t *d, avr_irq_t *e, avr_irq_t *f, char g) { abort(); }
int uart_pty_is_connected(uart_pty_t *b) { return 0; }
int pty_line_open(char uart) { return -1; }
int pty_line_read(uint8_t *b) { return 0; }
void pty_line_write(uint8_t b) {}
void pty_line_close(void) {}

/* The desktop transport answers $sync on stdin. The worker takes the
   same reply from its message queue without blocking a browser thread. */
EM_JS(void, next_reply, (char *line, int capacity), {
  stringToUTF8(Module['reply'](), line, capacity);
});

char *__real_fgets(char *, int, FILE *);
char *__wrap_fgets(char *line, int capacity, FILE *file) {
  if (file != stdin) return __real_fgets(line, capacity, file);
  next_reply(line, capacity);
  return line;
}
