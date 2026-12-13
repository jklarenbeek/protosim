/* Deterministic UART0 replay and streaming output assertions. */
#include "uart_replay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "sim.h"
#include "stimulus.h"

int uart_replay_matched;
int uart_replay_failed;

static FILE *input, *output;
static const unsigned char *text, *pattern;
static size_t *prefix, matched;
static int pending = EOF;
static int soft_ready;
static sim_cycles_t interval, remainder, fraction;
static uint32_t divisor;
static void (*observer)(uint8_t);
void uart_replay_observe(void (*fn)(uint8_t)) { observer = fn; }

/* Prefix lengths for Knuth-Morris-Pratt. No output history or line buffer:
   zero bytes are input like any other, including between partial matches. */
static int prepare_match(const char *marker) {
  size_t len = strlen(marker);
  pattern = (const unsigned char *)marker;
  if (!len || !(prefix = calloc(len, sizeof(*prefix)))) {
    fprintf(stderr, "ERROR: --exit-on-uart needs a nonempty marker that fits in memory\n");
    return -1;
  }
  for (size_t i = 1, n = 0; i < len; ++i) {
    while (n && pattern[n] != pattern[i]) n = prefix[n - 1];
    if (pattern[n] == pattern[i]) ++n;
    prefix[i] = n;
  }
  return 0;
}

static void receive(uint8_t byte) {
  if (observer) observer(byte);
  if (output && fputc(byte, output) == EOF) {
    perror("--uart0-out");
    uart_replay_failed = 1;
  }
  if (!pattern || uart_replay_matched) return;
  while (matched && pattern[matched] != byte) matched = prefix[matched - 1];
  if (pattern[matched] == byte) {
    ++matched;
    if (!pattern[matched]) uart_replay_matched = 1;
  }
}

static void soft_xon(void) { soft_ready = 1; }
static void soft_xoff(void) { soft_ready = 0; }

/* Accumulate the fractional cycle of an 8N1 byte instead of rounding
   every interval down, even for long traces. */
static sim_cycles_t next_interval(void) {
  fraction += remainder;
  if (fraction < divisor) return interval;
  fraction -= divisor;
  return interval + 1;
}

#ifdef PROTOSIM_CIRCUIT
/* Typed bytes use the existing 8N1 pacing, XON and software UART path.
   Never wake the processor just to poll an empty input queue. */
int uart_replay_interactive;
unsigned uart_replay_delay_ms;
static uint8_t keys[512];
static unsigned head, queued;
static int transmitting;
unsigned uart_replay_room(void) {
  return uart_replay_interactive ? sizeof keys - queued : 0;
}
static void rearm(void);
void uart_replay_queue(const uint8_t *bytes, unsigned count) {
  if (!count || count > uart_replay_room()) return;
  for (unsigned i = 0; i < count; ++i) keys[(head + queued++) % sizeof keys] = bytes[i];
  if (!transmitting) rearm();
}
#endif

static sim_cycles_t transmit(sim_cycles_t when, void *param) {
  if (pending == EOF) {
#ifdef PROTOSIM_CIRCUIT
    if (uart_replay_interactive) {
      if (!queued) {
        transmitting = 0;
        return 0;
      }
      pending = keys[head];
      head = (head + 1) % sizeof keys;
      --queued;
    } else
#endif
    if (input) {
      pending = fgetc(input);
      if (pending == EOF) {
        if (ferror(input)) {
          perror("--uart0-in-file");
          uart_replay_failed = 1;
        }
        return 0;
      }
    } else {
      if (!*text) return 0;
      pending = *text++;
    }
  }

  /* Only consume a byte when the emulated receiver accepts it. */
  if (stimulus_has_soft_uart()) {
    if (soft_ready) {
      stimulus_soft_uart_put((uint8_t)pending);
      pending = EOF;
    }
  } else if (sim->uart_send(0, (uint8_t)pending)) {
    pending = EOF;
  }
  return when + next_interval();
}

/* A reset drops the timer on some targets. Keep the stream position
   and any byte waiting for RX to be enabled. */
static void rearm(void) {
#ifdef PROTOSIM_CIRCUIT
  transmitting = 1;
#endif
  fraction = 0;
  sim_cycles_t wait = next_interval();
#ifdef PROTOSIM_CIRCUIT
  /* A half-duplex sketch may still be sending its startup prompt.
     Hold literal replay until the requested simulation time, even
     across a reset. Live keys and explicit input files are unaffected. */
  if (text && uart_replay_delay_ms) {
    sim_cycles_t start = (sim_cycles_t)sim->hz() * uart_replay_delay_ms / 1000;
    sim_cycles_t now = sim->now();
    if (start > now) wait += start - now;
  }
#endif
  sim->timer(wait, transmit, NULL);
}

static int same_file(const char *path, const char *capture) {
#ifdef _WIN32
  BY_HANDLE_FILE_INFORMATION a, b;
  HANDLE other = CreateFileA(capture, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (other == INVALID_HANDLE_VALUE) return 0;
  int same = GetFileInformationByHandle((HANDLE)_get_osfhandle(_fileno(input)), &a) &&
             GetFileInformationByHandle(other, &b) &&
             a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
             a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
  CloseHandle(other);
  return same;
#else
  struct stat a, b;
  return !stat(path, &a) && !stat(capture, &b) && a.st_dev == b.st_dev && a.st_ino == b.st_ino;
#endif
}

int uart_replay_start(const char *literal, const char *path, uint32_t baud,
                      const char *capture, const char *marker) {
  if (marker && prepare_match(marker)) return -1;
  if (literal || path) {
    sim_cycles_t cycles = (sim_cycles_t)sim->hz() * (baud ? 10 : 1);
    divisor = baud ? baud : 1000;
    interval = cycles / divisor;
    remainder = cycles % divisor;
    if (!interval) {
      fprintf(stderr, "ERROR: UART interval is less than one CPU cycle\n");
      return -1;
    }
    text = (const unsigned char *)literal;
    if (path && !(input = fopen(path, "rb"))) {
      perror(path);
      return -1;
    }
    if (path && capture && same_file(path, capture)) {
      fprintf(stderr, "ERROR: UART input and output must use different files\n");
      return -1;
    }
    sim->on_reset(rearm);
    rearm();
  }
  if (capture && !(output = fopen(capture, "wb"))) {
    perror(capture);
    return -1;
  }
  if (stimulus_has_soft_uart()) {
    const stimulus_bridge_t bridge = {receive, soft_xon, soft_xoff};
    stimulus_soft_uart_bridge(&bridge);
    soft_ready = 1;
  } else {
    sim->uart_listen(0, receive);
  }
  return 0;
}

int uart_replay_finish(void) {
  if (input) fclose(input);
  if (output && fclose(output)) {
    perror("--uart0-out");
    uart_replay_failed = 1;
  }
  free(prefix);
  return uart_replay_failed;
}
