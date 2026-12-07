/* sound.c - the PC speaker's sound effects: MM1's play_sound and timer interrupt (sprite_queue.c,
 * input_timer.c), MM3's sound_play and timer interrupt (player_move.c, system.c). */
#include "sound.h"

#define PORT_B          0x61            /* 8255 port B: bits 0-1 the speaker, driven by the timer's channel 2 */
#define SPEAKER_ON      0x03
#define PIT_CH2         0x42
#define PIT_CTRL        0x43
#define PIT_CH2_SQUARE  0xB6            /* channel 2, both bytes, square wave */

void (*sh_sound_tap)(int what, uint16_t n, const uint8_t *list, int x);

int sh_sound_start(const ShSound *s, uint16_t n)
{
    if (!V8(s->on_loc) || n > s->last) return 0;
    if (s->cli) set_if(0);
    V16(s->ptr_loc) = V16((uint16_t)(s->lists_loc + 2 * n));
    outb(PORT_B, inb(PORT_B) | SPEAKER_ON);
    if (sh_sound_tap) sh_sound_tap(SH_TAP_START, n, VPTR(V16(s->ptr_loc)), 0);
    set_if(1);
    return 1;
}

int sh_sound_now(const ShSound *s)
{
    uint16_t p = V16(s->ptr_loc);
    int best = -1;
    for (int n = 0; n <= s->last; n++) {
        uint16_t at = V16((uint16_t)(s->lists_loc + 2 * n));
        if (at <= p && (best < 0 || at >= V16((uint16_t)(s->lists_loc + 2 * best)))) best = n;
    }
    return best;
}

int sh_sound_tick(const ShSound *s)
{
    uint16_t note = V16(V16(s->ptr_loc));
    if (note == 0) {
        outb(PORT_B, inb(PORT_B) & (uint8_t)~SPEAKER_ON);
    } else {
        V16(s->ptr_loc) += 2;
        outb(PIT_CTRL, PIT_CH2_SQUARE);
        outb(PIT_CH2, note & 0xFF);
        outb(PIT_CH2, note >> 8);
    }
    if (sh_sound_tap) sh_sound_tap(SH_TAP_TICK, 0, NULL, 0);
    if (--V16(s->tick_div_loc) != 0) return 0;
    V16(s->tick_div_loc) = 4;
    if (s->ticks_loc) V16(s->ticks_loc)++;
    return 1;
}
