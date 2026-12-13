#ifndef PROTOSIM_UART_REPLAY_H
#define PROTOSIM_UART_REPLAY_H

#include <stdint.h>

/* Headless UART0, one simulation per invocation. A zero baud rate selects
   the original one-millisecond interval. */
int uart_replay_start(const char *literal, const char *path, uint32_t baud,
                      const char *capture, const char *marker);
extern int uart_replay_matched;
extern int uart_replay_failed;
int uart_replay_finish(void);
#ifdef PROTOSIM_CIRCUIT
extern int uart_replay_interactive;
extern unsigned uart_replay_delay_ms;
unsigned uart_replay_room(void);
void uart_replay_queue(const uint8_t *bytes, unsigned count);
#endif
/* An optional device can observe TX alongside capture and assertions. */
void uart_replay_observe(void (*fn)(uint8_t));

#endif
