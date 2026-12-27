/* Shared by both cores: mailbox layout and the ray caster itself. */
#ifndef DUO_SHARED_H
#define DUO_SHARED_H
#include <stdint.h>

#ifndef USE_MUL
#define USE_MUL 1   /* build a core with -DUSE_MUL=0 if it lacks the MUL zp instruction */
#endif

typedef struct {
    volatile uint8_t ready, req, ack;
    uint16_t px, py, a;                 /* camera: 8.8 position, 0..1023 angle */
    const uint8_t  *map;                /* tables live in core 1's image, */
    const uint8_t  *height;             /* which is in shared RAM         */
    const uint16_t *delta, *colang, *fish;
    uint8_t h[64], sh[64];              /* results, one per screen column */
} duo_mbox_t;

#ifndef MB
#define MB ((duo_mbox_t *)0x7800)       /* the free message-passing area */
#endif
#define DUO_READY 0xA5

#if USE_MUL
extern uint8_t mf;                      /* mulscale.s */
extern uint16_t md;
#pragma zpsym ("mf")
#pragma zpsym ("md")
uint16_t mul_scale(void);
#define scale(d, f) (mf = (f), md = (d), mul_scale())
#else
static uint16_t scale(uint16_t d, uint8_t f)
{
    return (uint16_t)((d >> 8) * f) + (uint16_t)((uint16_t)((d & 0xFF) * f) >> 8);
}
#endif

/* cast columns first, first+step, ... and store height and shade */
static void cast_columns(uint8_t first, uint8_t step)
{
    static uint16_t px, py, a, q, dx, dy, sx, sy, dist;
    static const uint8_t *map;
    static uint8_t col, cell, stx, sty, side, f;

    px = MB->px;
    py = MB->py;
    map = MB->map;
    for (col = first; col < 64; col += step) {
        a = (MB->a + MB->colang[col]) & 1023;
        q = a & 511;
        if (q > 256) q = 512 - q;
        dx = MB->delta[q];
        dy = MB->delta[256 - q];

        f = (uint8_t)px;
        if (((a + 256) & 1023) >= 512) stx = 255; else { stx = 1; f = 255 - f; }
        sx = scale(dx, f);
        f = (uint8_t)py;
        if (a & 512) sty = 240; else { sty = 16; f = 255 - f; }
        sy = scale(dy, f);

        cell = (uint8_t)((py >> 8) << 4) | (uint8_t)(px >> 8);
        do {
            if (sx < sy) { cell += stx; dist = sx; sx += dx; side = 0; }
            else         { cell += sty; dist = sy; sy += dy; side = 1; }
        } while (!map[cell]);

        dist = scale(dist, (uint8_t)MB->fish[col]) >> 2;
        MB->h[col] = MB->height[dist < 2048 ? dist : 2047];
        MB->sh[col] = (uint8_t)(((map[cell] - 1) << 1) | side);
    }
}
#endif

