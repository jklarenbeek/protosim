#include <stdint.h>
#include <avr/io.h>
#include <util/delay.h>

/* Optional circuit display. Set WATCH_LEDS=0 for the original memory-only probe. */
#ifndef WATCH_LEDS
#define WATCH_LEDS 1
#endif

typedef struct {
    uint16_t hp;
    uint8_t x;
    uint8_t y;
} player_t;

volatile player_t player = {100, 10, 20};

void __attribute__((noinline)) update_player(uint8_t dx, uint8_t dy) {
    player.x += dx;
    player.y += dy;
    if (player.hp > 0) player.hp--;
}

int main(void) {
#if WATCH_LEDS
    DDRB |= _BV(PB0) | _BV(PB1);
#endif
    while (1) {
        update_player(1, 2);
#if WATCH_LEDS
        PORTB = (PORTB & ~(_BV(PB0) | _BV(PB1))) |
                ((player.x & 1) ? _BV(PB0) : 0) | (player.hp ? _BV(PB1) : 0);
#endif
        _delay_ms(10);
    }
    return 0;
}
