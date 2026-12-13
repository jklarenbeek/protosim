/* Arrange Timer 0 overflow while interrupts are masked. SEI lets the
 * next instruction finish before simavr dispatches the pending vector. */
#include <avr/io.h>
.text
.global __vectors, main, outer, inner, irq_handler, irq_helper, tail, done
__vectors:
    jmp main
#ifdef NESTED
    .org 4*TIMER1_OVF_vect_num
    jmp timer1
#endif
    .org 4*TIMER0_OVF_vect_num
    jmp irq_handler
main:
#ifdef REPEAT
    cli
#endif
    call outer
done:
#ifdef REPEAT
    rjmp main
#else
    rjmp done
#endif
outer:
    ldi r16,1
    sts TIMSK0,r16
    ldi r17,254
    out _SFR_IO_ADDR(TCCR0B),r16
    out _SFR_IO_ADDR(TCNT0),r17
    .rept 5
    nop
    .endr
#ifndef ON_RETURN
    sei
#endif
    call inner
    call tail
    ret
inner:
    nop
    nop
#ifdef ON_RETURN
    sei
#endif
    ret
irq_handler:
    out _SFR_IO_ADDR(TCCR0B),r1
#ifdef NESTED
    sts TIMSK1,r16
    sts TCCR1B,r16
    ldi r17,255
    sts TCNT1H,r17
    dec r17
    sts TCNT1L,r17
    .rept 5
    nop
    .endr
    sei
#endif
    call irq_helper
    reti
irq_helper:
    nop
    ret
tail:
    nop
    ret
#ifdef NESTED
.global timer1
timer1:
    sts TCCR1B,r1
    call tail
    reti
#endif
