/* A bounded RAM shell for the Uno. Eight directory entries including
 * directories, no heap, one level of script execution, no host access. */
#include "../circuits/lab.h"
#include <avr/interrupt.h>

#ifndef SLOTS
#define SLOTS 8
#endif
#if SLOTS < 1 || SLOTS > 12
#error The Uno lab allows 1 to 12 RAM entries
#endif
#define BUFSIZE 80
#define ROOT 255
typedef struct {
  char name[10], text[64];
  uint8_t parent;
  bool directory;
} entry;
static entry files[SLOTS];
static uint8_t cwd = ROOT;
static volatile uint8_t head, tail, overflow, fifo[128];

ISR(USART_RX_vect) {
  uint8_t c = UDR0, next = (head + 1) & 127;
  if (next == tail)
    overflow = 1;
  else {
    fifo[head] = c;
    head = next;
  }
}
static uint8_t find(const char *name, bool create, bool directory) {
  uint8_t slot = ROOT;
  if (!name || !*name || strlen(name) >= sizeof files[0].name || strchr(name, '/') || !strcmp(name, "..") ||
      !strcmp(name, "."))
    return ROOT;
  for (uint8_t i = 0; i < SLOTS; i++) {
    if (!files[i].name[0])
      slot = i;
    else if (files[i].parent == cwd && !strcmp(name, files[i].name))
      return i;
  }
  if (!create || slot == ROOT) return ROOT;
  files[slot] = (entry){.parent = cwd, .directory = directory};
  strcpy(files[slot].name, name);
  return slot;
}
static void path(uint8_t idx) {
  if (idx == ROOT) return;
  path(files[idx].parent);
  out('/');
  ram(files[idx].name);
}

#define IS(s) (!strcmp_P(cmd, PSTR(s)))
static bool command(char *buf, bool script) {
  char *rest, *cmd = strtok_r(buf, " ", &rest);
  if (!cmd) return true;
  if (IS("echo")) {
    if (!rest) return false;
    char *redir = strchr(rest, '>');
    if (!redir) {
      ram(rest);
      say("\r\n");
      return true;
    }
    *redir++ = 0;
    bool append = *redir == '>';
    if (append) redir++;
    while (*redir == ' ')
      ++redir;
    size_t n = strlen(rest);
    while (n && rest[n - 1] == ' ')
      rest[--n] = 0;
    if (n >= sizeof files[0].text || strchr(redir, ' ')) return false;
    uint8_t slot = find(redir, true, false);
    if (slot == ROOT || files[slot].directory) return false;
    char *dst = files[slot].text;
    size_t at = append ? strlen(dst) : 0;
    if (at + n >= sizeof files[slot].text) return false;
    strcpy(dst + at, rest);
    return true;
  }
  char *arg = strtok_r(NULL, " ", &rest);
  if (IS("help"))
    say("ls pwd cd mkdir touch echo > >> cat rm run write read adc free uname clear\r\n");
  else if (IS("uname"))
    say("TinyUnix / ATmega328P\r\n");
  else if (IS("clear"))
    say("\033[2J\033[H");
  else if (IS("ls") || IS("free")) {
    uint8_t available = 0;
    for (uint8_t i = 0; i < SLOTS; i++) {
      if (!files[i].name[0])
        available++;
      else if (IS("ls") && files[i].parent == cwd) {
        ram(files[i].name);
        if (files[i].directory) out('/');
        say("\r\n");
      }
    }
    if (IS("free")) line(available);
  } else if (IS("pwd")) {
    if (cwd == ROOT) out('/');
    path(cwd);
    say("\r\n");
  } else if (IS("adc"))
    line(measure(0));
  else if (IS("read"))
    line(!!(PINB & _BV(PB5)));
  else if (IS("write")) {
    if (!arg || strlen(arg) != 1 || (*arg != '0' && *arg != '1')) return false;
    PORTB = *arg == '1' ? _BV(PB5) : 0;
  } else if (IS("cd") && arg && !strcmp(arg, "/"))
    cwd = ROOT;
  else if (IS("cd") && arg && !strcmp(arg, "..")) {
    if (cwd != ROOT) cwd = files[cwd].parent;
  } else {
    uint8_t slot = find(arg, IS("touch") || IS("mkdir"), IS("mkdir"));
    if (slot == ROOT) return false;
    entry *e = &files[slot];
    if (IS("rm")) {
      for (uint8_t i = 0; i < SLOTS; i++)
        if (files[i].name[0] && files[i].parent == slot) return false;
      e->name[0] = 0;
    } else if (IS("cd") && e->directory)
      cwd = slot;
    else if (IS("mkdir"))
      return e->directory;
    else if (e->directory)
      return false;
    else if (IS("touch"))
      return true;
    else if (IS("cat")) {
      ram(e->text);
      say("\r\n");
    } else if (IS("run") && !script) {
      // Snapshot before running so even a script removing itself is safe.
      char copy[sizeof e->text], *next;
      strcpy(copy, e->text);
      for (char *p = strtok_r(copy, ";", &next); p; p = strtok_r(NULL, ";", &next))
        if (!command(p, true)) return false;
    } else
      return false;
  }
  return true;
}
int main(void) {
  lab_init();
  DDRB = _BV(PB5);
  UCSR0B |= _BV(RXCIE0);
  sei();
  char buffer[BUFSIZE];
  uint8_t n = 0;
  bool discard = false;
  say("RAM shell / help\r\n$ ");
  for (;;) {
    if (head == tail) continue;
    char c = fifo[tail];
    tail = (tail + 1) & 127;
    if (overflow) {
      discard = true;
      overflow = 0;
    }
    if (c == '\r' || c == '\n') {
      if (!n && !discard) continue;
      buffer[n] = 0;
      say("\r\n");
      if (discard || !command(buffer, false)) say("error\r\n");
      discard = false;
      n = 0;
      say("$ ");
    } else if (!discard && (c == 8 || c == 127)) {
      if (n) {
        --n;
        say("\b \b");
      }
    } else if (!discard && c >= 32) {
      if (n == sizeof buffer - 1)
        discard = true;
      else {
        buffer[n++] = c;
        out(c);
      }
    }
  }
}
