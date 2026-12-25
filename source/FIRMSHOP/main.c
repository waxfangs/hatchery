/* FIRMSHOP on the JT-4000 Micro: the panel, the keys and USB MIDI, joined to engine.c, which is the instrument.
 * The recipe below is what HATCHERY's workshop overwrites in the finished .bin. Built with github.com/HelgeSverre/jt4000-sdk
 *   knobs, SELECT, six buttons, touch keys   whatever the recipe's HANDS say (engine.c)
 *   USB MIDI                                 notes; CC74 and CC71 are the two knobs
 *   OSC+SETTINGS                             held together: update mode */
#pragma GCC optimize ("no-tree-loop-distribute-patterns")
#include "jt4000.h"
#include "engine.h"

__attribute__((used)) const volatile recipe_t recipe = {SHOP_MAGIC, {0, 1, 0, 3}, 1225, "FIRMSHOP", 4, {0, 0, 0}};

static void render(int16_t *out, int n)
{
    for (int i = 0; i < n; i += SHOP_BLOCK) shop_render(out + i);
    jt_filter((uint16_t)(shop_cut() * (1 / 0.0095f)), (uint16_t)(shop_peak() * 1000));
}

/* bits 0..5: OSC LFO FILTER AMP ARP SETTINGS, bit 6: SELECT. Debounced. */
static uint8_t buttons(void)
{
    static uint8_t state, count[7];
    uint8_t k = jt_keys_raw(0), raw = 0;
    if (jt_button_osc()) raw |= 1;
    if (k & JT_KEY_LFO) raw |= 2;
    if (k & JT_KEY_FILTER) raw |= 4;
    if (k & JT_KEY_AMP) raw |= 8;
    if (k & JT_KEY_ARP) raw |= 16;
    if (jt_button_settings()) raw |= 32;
    if (k & JT_KEY_SELECT) raw |= 64;
    for (int i = 0; i < 7; i++) {
        bool on = raw >> i & 1, was = state >> i & 1;
        if (on == was) count[i] = 0;
        else if (++count[i] >= (on ? 2 : 4)) { state ^= (uint8_t)(1u << i); count[i] = 0; }
    }
    return state;
}
static float pot(int i) { float v = (float)jt_pot(i) * (1 / 4000.0f); return v > 1 ? 1 : v; }

int main(void)
{
    static recipe_t r;
    static float knob[2], cc[2] = {-1, -1}, cc_pot[2];
    uint8_t held = 0, lights = 0xFF, ev[4];
    uint16_t last_bits = 0, stable = 0, touched = 0;
    int quiet = 0, frame = 0, still = 0, hello = 60;
    const volatile uint8_t *from = (const volatile uint8_t *)&recipe;
    for (unsigned i = 0; i < sizeof r; i++) ((volatile uint8_t *)&r)[i] = from[i];
    r.name[11] = 0;

    jt_init();
    for (int i = 0; i < 2; i++) knob[i] = pot(i);
    shop_start(&r, 4);                          /* four seconds to come up */
    shop_knobs(knob[0], knob[1]);
    jt_audio_init(render);
    jt_usb_init();
    for (int i = 0; i < 6; i++) { held = buttons(); jt_delay_ms(8); }
    int32_t enc = jt_encoder(), e_last = enc;

    for (;;) {
        jt_delay_ms(8);
        jt_poll_escape();

        uint8_t b = buttons(), changed = b ^ held;
        held = b;
        for (int i = 0; i < 6; i++) if (changed >> i & 1) { jt_irq_off(); shop_button(i, b >> i & 1); jt_irq_on(); }
        if (changed & b & 64) { jt_irq_off(); shop_press(); jt_irq_on(); }

        /* touch keys: two agreeing readings to change, a few empty ones to let go */
        uint16_t bits = jt_keyboard();
        if (bits && bits == last_bits) { stable = bits; quiet = 0; }
        else if (!bits && ++quiet >= 3) stable = 0;
        last_bits = bits;
        uint16_t moved = stable ^ touched;
        touched = stable;
        for (int k = 0; k < JT_KEYBOARD_KEYS; k++)
            if (moved & JT_KEYBOARD_BIT(k)) { jt_irq_off(); shop_note(47 + k, (touched & JT_KEYBOARD_BIT(k)) != 0); jt_irq_on(); }

        /* SELECT: 16 steps a turn. A nudge that never became a step is forgotten. */
        int32_t e = jt_encoder(), d = (e - enc) / 12;
        still = e == e_last ? still + 1 : 0;
        e_last = e;
        if (d) { enc += d * 12; jt_irq_off(); shop_turn((int)d); jt_irq_on(); }
        else if (still > 90) enc = e;

        while (jt_midi_get(ev)) {
            int kind = ev[0] & 0x0F, n = ev[2] & 127;
            if (kind == 9 || kind == 8) {       /* a MIDI key plays while it's held, whatever the hands */
                bool down = kind == 9 && ev[3];
                jt_irq_off(); shop_midi(n, down); jt_irq_on();
            } else if (kind == 0xB && (n == 74 || n == 71)) {
                int i = n == 71;
                cc[i] = (float)ev[3] * (1 / 127.0f); cc_pot[i] = pot(i);
            }
        }
        /* the knobs, unless a controller has spoken since they last moved */
        for (int i = 0; i < 2; i++) {
            float v = pot(i), move = v - cc_pot[i];
            if (cc[i] >= 0 && (move > 0.03f || move < -0.03f)) cc[i] = -1;
            knob[i] += ((cc[i] >= 0 ? cc[i] : v) - knob[i]) * 0.12f;
        }
        jt_irq_off(); shop_knobs(knob[0], knob[1]); jt_irq_on();

        if (++frame & 3) continue;
        uint8_t l = (uint8_t)shop_lights();
        if (l != lights) { lights = l; jt_leds(l); }
        shop_draw(0.036f);
        jt_oled_clear();
        if (hello) {                            /* its name first */
            hello--;
            int n = 0;
            while (r.name[n]) n++;
            int big = n <= 8 ? 2 : 1;
            jt_oled_text_big(64 - n * 4 * big, 16 - 4 * big, r.name, big);
        } else
            for (int i = 0; i < 512; i++)
                for (int y = 0; shop_screen[i] >> y; y++) if (shop_screen[i] >> y & 1) jt_oled_pixel(i & 127, (i >> 7) * 8 + y, true);
        jt_oled_flush();
    }
}
