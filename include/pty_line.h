#ifndef PTY_LINE_H
#define PTY_LINE_H

#include <stdint.h>

/* One UART, using /tmp/simavr-uart<uart> on Unix or a loopback TCP
   socket on Windows. The simulation loop reads and writes without blocking. */
int pty_line_open(char uart);
int pty_line_read(uint8_t *byte); /* 1 when a byte was there */
void pty_line_write(uint8_t byte);
void pty_line_close(void);

#endif /* PTY_LINE_H */
