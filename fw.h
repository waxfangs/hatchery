/* HATCHERY - firmware files: is this one safe to send? And the shelf of folders they live in. */
#ifndef FW_H
#define FW_H
#include <stdint.h>

#define FW_SIZE 0x18000            /* every image is exactly this long: 98,304 bytes */
#define FW_KEY "-MakeLoveNotWar-"  /* the synth's own key, published with the kit */

/* what's wrong with an image, in a few plain words, or NULL if the synth would take it.
 * The same checks as the kit's tools/flash.py. */
const char *fw_check(const uint8_t *img, long size);
void fw_decrypt(const uint8_t *in, uint8_t *out, int n, uint32_t cbc[2]);   /* cbc carries on between calls */
void fw_encrypt(const uint8_t *in, uint8_t *out, int n, uint32_t cbc[2]);
extern const uint32_t FW_IV[2];

#define FW_MAX 200
typedef struct {
    char dir[300], bin[600], pic[600];   /* bin or pic is empty if the folder has none */
    char name[64], text[2][80];
    int bins;                            /* how many .bin files are in there */
} Fw;
extern Fw shelf[FW_MAX];
extern int shelf_n;
int  shelf_scan(const char *root);       /* 1 if something changed since the last look */
uint8_t *fw_load(const Fw *f, const char **why);   /* the whole image, checked (free it). NULL and why if not */
#endif
