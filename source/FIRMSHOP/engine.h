/* FIRMSHOP, the instrument made of parts. The same engine runs in the synth and in HATCHERY's workshop on the Brick:
 * no hardware, no libraries, no libm. A recipe picks one part of each sort; every firmware carries all of them. */
#ifndef ENGINE_H
#define ENGINE_H
#include <stdint.h>
#define SHOP_MAGIC "FIRMSHOP-RECIPE5"        /* raise the number whenever parts are added, or change place or meaning */
#define SHOP_BODIES 39
#define SHOP_BEHAVIORS 8
#define SHOP_HANDS 6
#define SHOP_FACES 8
#define SHOP_BLOCK 32                        /* samples, 1 ms */
enum { P_BODY, P_BEHAVIOR, P_HANDS, P_FACE, P_SORTS };
typedef struct {
    char magic[16];
    uint8_t part[P_SORTS];
    uint32_t seed;                           /* small differences: no two are quite alike */
    char name[12];                           /* ends with a 0 */
    uint8_t under, spare[3];                 /* the body underneath, plus 1. 0: nothing there. (Recipes before 3 end at the name) */
} recipe_t;

void shop_start(const recipe_t *r, float fade_seconds);
void shop_render(int16_t *out);              /* SHOP_BLOCK samples, before the analog filter */
float shop_cut(void);                        /* the analog filter: octaves above 30 Hz, 1.6..9.5 */
float shop_peak(void);                       /* and 0..1 */
void shop_note(int note, int down);          /* touch keys are 47..62 */
void shop_midi(int note, int down);           /* sounds while held, whatever the hands */
void shop_knobs(float left, float right);    /* 0..1 */
void shop_turn(int steps);                   /* SELECT */
void shop_press(void);
void shop_button(int which, int down);       /* 0..5: OSC LFO FILTER AMP ARP SETTINGS */
int  shop_lights(void);                      /* bits 0..5 */
extern uint8_t shop_screen[512];             /* 128 x 32, a byte is 8 dots downwards */
void shop_draw(float seconds);               /* since the last one */
#endif
