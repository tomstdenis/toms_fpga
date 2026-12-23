/*
 * VOXEL STRIKE 65 v2 - 3D Voxel Gunship for timmy65 (65C02 / cc65)
 *
 * Streams a 256x256 (64 KB) ridged mountain world from 4Mbit QPI SRAM (bank 0)
 * into a 64x64 toroidal window in main RAM, with directional sunlight shading,
 * hover-and-look flight, and 3D sky drone combat.
 *
 * NES pad (bank 3): LEFT/RIGHT turn, UP/DOWN pitch up/down (stays aimed),
 *                   Hold A to fly forward (release to hover),
 *                   B fire cannons, START pause, SEL+START quit
 * UART:             A/D turn, W/S pitch, J thrust, SPACE fire, P pause, Q quit
 * Build with --cpu 65C02.
 */
#include <stdint.h>
#include <string.h>
#include "timmy65.h"

#define PAD_BANK    3u
#define SRAM_BANK   0u
#define SRAM_DUMMY  2u

#define VW          64      /* 3D viewport width (cols 0..63) */
#define VH          44      /* 3D viewport height (rows 2..45) */
#define VY          2       /* top row of 3D viewport */
#define FRAME_VS    3u      /* 60/3 = 20 FPS target */
#define WATER_LVL   32u     /* sea level height */
#define MAX_TGTS    6       /* simultaneous 3D drones */
#define NSTEPS      24      /* raymarch steps (1 cell/step = 24 cell radius) */

/* NES face buttons: A = bit 0 (PAD_B), B = bit 1 (PAD_Y) */
#define NES_A       PAD_B
#define NES_B       PAD_Y

#ifndef VGA_PTR
#define VGA_PTR     ((uint8_t *)VGA_MEM_BASE)
#endif

/* 256-entry signed sine table (-127..127); cos(a) = sin(a + 64) */
static const int8_t sin256[256] = {
       0,   3,   6,   9,  12,  16,  19,  22,  25,  28,  31,  34,  37,  40,  43,  46,
      49,  51,  54,  57,  60,  63,  65,  68,  71,  73,  76,  78,  81,  83,  85,  88,
      90,  92,  94,  96,  98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116,
     117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127,
     127, 127, 127, 127, 126, 126, 126, 125, 125, 124, 123, 122, 122, 121, 120, 118,
     117, 116, 115, 113, 112, 111, 109, 107, 106, 104, 102, 100,  98,  96,  94,  92,
      90,  88,  85,  83,  81,  78,  76,  73,  71,  68,  65,  63,  60,  57,  54,  51,
      49,  46,  43,  40,  37,  34,  31,  28,  25,  22,  19,  16,  12,   9,   6,   3,
       0,  -3,  -6,  -9, -12, -16, -19, -22, -25, -28, -31, -34, -37, -40, -43, -46,
     -49, -51, -54, -57, -60, -63, -65, -68, -71, -73, -76, -78, -81, -83, -85, -88,
     -90, -92, -94, -96, -98,-100,-102,-104,-106,-107,-109,-111,-112,-113,-115,-116,
    -117,-118,-120,-121,-122,-122,-123,-124,-125,-125,-126,-126,-126,-127,-127,-127,
    -127,-127,-127,-127,-126,-126,-126,-125,-125,-124,-123,-122,-122,-121,-120,-118,
    -117,-116,-115,-113,-112,-111,-109,-107,-106,-104,-102,-100, -98, -96, -94, -92,
     -90, -88, -85, -83, -81, -78, -76, -73, -71, -68, -65, -63, -60, -57, -54, -51,
     -49, -46, -43, -40, -37, -34, -31, -28, -25, -22, -19, -16, -12,  -9,  -6,  -3
};

/* Perspective scale for dist = 1.5 .. 24.5 cells, used with (mul8() >> 7) */
static const uint8_t inv_z[NSTEPS] = {
    147,  88,  63,  49,  40,  34,  29,  26,
     23,  21,  19,  18,  16,  15,  14,  13,
     13,  12,  11,  11,  10,  10,   9,   9
};

/* Active 64x64 heightmap window (4 KB) + chunk-streaming buffer */
static uint8_t  hmap[4096];
static uint8_t  chunk_buf[256];
static uint16_t rowoff[VH];

/* Player state: 8.8 fixed point in 256x256 world */
static uint16_t px, py;
static uint8_t  pz;             /* altitude 45..230 */
static uint8_t  yaw;            /* 0..255 */
static int8_t   pitch;          /* -12 (down) .. +16 (up) */
static uint8_t  speed;
static uint8_t  sram_ok;
static uint8_t  win_cx, win_cy; /* current 16-cell chunk origin (0..15) */

/* Game state */
static uint16_t score;
static uint8_t  wave, fire_fx, hit_fx, lock_on, tick;
static uint8_t  tx[MAX_TGTS], ty[MAX_TGTS], tz[MAX_TGTS], talive[MAX_TGTS];
static uint16_t rng = 0x5150u;
static uint8_t  vcount, quit_flag, pause_req, start_req;
static uint8_t  k_up, k_dn, k_lt, k_rt, k_fire, k_thrust;
static uint8_t  pad, pad_edge;

#ifdef __CC65__
#pragma bss-name (push, "ZEROPAGE")
#endif
static uint8_t *vp;
static uint8_t  vn, vc;
static uint8_t  ma, mb;
#ifdef __CC65__
#pragma zpsym ("vp")
#pragma zpsym ("vn")
#pragma zpsym ("vc")
#pragma zpsym ("ma")
#pragma zpsym ("mb")
#pragma bss-name (pop)
#endif

/* ---------------- Fast 65C02 Kernels ---------------- */
static uint16_t mul8(void) {
#ifdef __CC65__
    asm("lda #0");
    asm("ldx #8");
    asm("lsr %v", ma);
m_next:
    asm("bcc %g", m_skip);
    asm("clc");
    asm("adc %v", mb);
m_skip:
    asm("ror a");
    asm("ror %v", ma);
    asm("dex");
    asm("bne %g", m_next);
    asm("tax");
    asm("lda %v", ma);
    return __AX__;
#else
    return (uint16_t)ma * mb;
#endif
}

/* Fill vn cells down a screen column starting at vp with vc */
static void vfill(void) {
#ifdef __CC65__
    asm("ldx %v", vn);
    asm("beq %g", vf_done);
vf_loop:
    asm("lda %v", vc);
    asm("sta (%v)", vp);
    asm("lda %v", vp);
    asm("clc");
    asm("adc #80");
    asm("sta %v", vp);
    asm("bcc %g", vf_nc);
    asm("inc %v+1", vp);
vf_nc:
    asm("dex");
    asm("bne %g", vf_loop);
vf_done:
    return;
#else
    while (vn--) { *vp = vc; vp += 80; }
#endif
}

static void span(uint8_t x, uint8_t a, uint8_t b, uint8_t ch) {
    if (a >= b) return;
    vp = VGA_PTR + rowoff[a] + x;
    vn = (uint8_t)(b - a);
    vc = ch;
    vfill();
}

static void text(uint8_t x, uint8_t y, const char *s) {
    uint8_t *p = VGA_PTR + (uint16_t)y * 80u + x;
    while (*s) *p++ = (uint8_t)*s++;
}

static void put_u16(uint8_t x, uint8_t y, uint16_t v) {
    char buf[6];
    uint8_t i = 5;
    buf[5] = 0;
    do {
        buf[--i] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v && i);
    while (i) buf[--i] = ' ';
    text(x, y, buf);
}

static uint8_t rnd(void) {
    rng ^= rng << 7;
    rng ^= rng >> 9;
    rng ^= rng << 8;
    return (uint8_t)rng;
}

/* ---------------- Input & Timing ---------------- */
static void vsync_poll(void) {
    uint8_t c;
    if (INT_PENDING & INT_VGA_VSYNC_MASK) {
        INT_PENDING = INT_VGA_VSYNC_MASK;
        ++vcount;
    }
    while (UART_STATUS & UART_STATUS_RX_READY) {
        c = UART_DATA;
        if (c == ' ') { k_fire = 3; start_req = 1; continue; }
        switch (c | 0x20) {
        case 'w': k_up = 3; break;
        case 's': k_dn = 3; break;
        case 'a': k_lt = 3; break;
        case 'd': k_rt = 3; break;
        case 'j': k_thrust = 6; break;
        case 'p': pause_req = 1; break;
        case 'q': quit_flag = 1; break;
        }
    }
}

static void wait_frame(uint8_t n) {
    do { vsync_poll(); } while (vcount < n && !quit_flag);
    vcount = 0;
}

static void read_input(void) {
    uint8_t cur, prev;
    controller_poll_update(PAD_BANK);
    cur = (uint8_t)pad1_state;
    prev = (uint8_t)pad1_prev;
    if (cur == 0xFF) cur = 0;
    pad_edge = cur & (uint8_t)~prev;
    pad = cur;
    if (k_up)     { --k_up;     pad |= PAD_UP; }
    if (k_dn)     { --k_dn;     pad |= PAD_DOWN; }
    if (k_lt)     { --k_lt;     pad |= PAD_LEFT; }
    if (k_rt)     { --k_rt;     pad |= PAD_RIGHT; }
    if (k_thrust) { --k_thrust; pad |= NES_A; }
    if (k_fire)   { --k_fire;   pad |= NES_B; }
    if (pad_edge & PAD_START) {
        if (cur & PAD_SELECT) quit_flag = 1; else pause_req = 1;
        start_req = 1;
    }
}

/* ---------------- QPI SRAM 64KB World Streamer ---------------- */
/* Ridged alpine peaks, canyons, and sea channels */
static uint8_t world_height(uint8_t wx, uint8_t wy) {
    int16_t a, b, c, h;
    a = (int16_t)sin256[(uint8_t)(wx * 5u)] + (int16_t)sin256[(uint8_t)(wy * 5u + 64u)];
    b = (int16_t)sin256[(uint8_t)(wx * 9u + wy * 7u)];
    c = (int16_t)sin256[(uint8_t)(wx * 13u - wy * 11u)];
    if (b < 0) b = -b;                          /* sharp mountain ridges */
    h = (a >> 2) + (b >> 1) + (c >> 3) + 68;
    if (h < (int16_t)WATER_LVL) h = WATER_LVL;
    if (h > 225) h = 225;
    return (uint8_t)h;
}

/* Load one 16x16 chunk (cx, cy in 0..15) into its toroidal slot in hmap[4096] */
static void load_chunk(uint8_t cx, uint8_t cy) {
    uint8_t y, *dst;
    uint32_t addr;
    uint16_t base;

    cx &= 15u; cy &= 15u;
    if (sram_ok) {
        addr = ((uint32_t)cy << 12) | ((uint32_t)cx << 8);
        qpi_read_bytes(SRAM_BANK, addr, chunk_buf, 256, SRAM_DUMMY);
    } else {
        uint8_t x, i = 0;
        for (y = 0; y < 16; ++y)
            for (x = 0; x < 16; ++x)
                chunk_buf[i++] = world_height((uint8_t)((cx << 4) | x), (uint8_t)((cy << 4) | y));
    }

    base = ((uint16_t)(cy & 3u) << 10) | ((uint16_t)(cx & 3u) << 4);
    for (y = 0; y < 16; ++y) {
        dst = hmap + base + ((uint16_t)y << 6);
        memcpy(dst, chunk_buf + ((uint16_t)y << 4), 16);
    }
}

static void init_world(void) {
    static const uint8_t pat[8] = { 0xA5,0x5A,0xC3,0x3C,0x65,0x02,0xDE,0xAD };
    uint8_t cx, cy, x, y, i;

    qpi_enter_qio(SRAM_BANK);
    qpi_write_bytes(SRAM_BANK, 0x7FF00UL, pat, 8);
    qpi_read_bytes(SRAM_BANK, 0x7FF00UL, chunk_buf, 8, SRAM_DUMMY);
    sram_ok = !memcmp(chunk_buf, pat, 8);

    if (sram_ok) {
        text(20, 24, "FORGING 64KB VOXEL WORLD IN QPI SRAM...");
        for (cy = 0; cy < 16; ++cy) {
            for (cx = 0; cx < 16; ++cx) {
                i = 0;
                for (y = 0; y < 16; ++y)
                    for (x = 0; x < 16; ++x)
                        chunk_buf[i++] = world_height((uint8_t)((cx << 4) | x), (uint8_t)((cy << 4) | y));
                qpi_write_bytes(SRAM_BANK, ((uint32_t)cy << 12) | ((uint32_t)cx << 8), chunk_buf, 256);
            }
            VGA_PTR[26u * 80u + 32u + cy] = 0xDB;
        }
    }

    /* Prime the initial 4x4 chunk window centered around (32, 32) */
    win_cx = 0; win_cy = 0;
    for (cy = 0; cy < 4; ++cy)
        for (cx = 0; cx < 4; ++cx)
            load_chunk(cx, cy);
}

/* Keep the 64x64 window centered on the player (>=24 cells margin all around) */
static void stream_chunks(void) {
    uint8_t pcx = (uint8_t)((px >> 12) & 15u);
    uint8_t pcy = (uint8_t)((py >> 12) & 15u);
    uint8_t want_cx = (uint8_t)((pcx - ((px & 0x0800u) ? 1u : 2u)) & 15u);
    uint8_t want_cy = (uint8_t)((pcy - ((py & 0x0800u) ? 1u : 2u)) & 15u);
    uint8_t i;

    while (win_cx != want_cx) {
        if (((uint8_t)(want_cx - win_cx) & 15u) < 8u) {
            win_cx = (uint8_t)((win_cx + 1u) & 15u);
            for (i = 0; i < 4; ++i) load_chunk((uint8_t)(win_cx + 3u), (uint8_t)(win_cy + i));
        } else {
            win_cx = (uint8_t)((win_cx - 1u) & 15u);
            for (i = 0; i < 4; ++i) load_chunk(win_cx, (uint8_t)(win_cy + i));
        }
    }
    while (win_cy != want_cy) {
        if (((uint8_t)(want_cy - win_cy) & 15u) < 8u) {
            win_cy = (uint8_t)((win_cy + 1u) & 15u);
            for (i = 0; i < 4; ++i) load_chunk((uint8_t)(win_cx + i), (uint8_t)(win_cy + 3u));
        } else {
            win_cy = (uint8_t)((win_cy - 1u) & 15u);
            for (i = 0; i < 4; ++i) load_chunk((uint8_t)(win_cx + i), win_cy);
        }
    }
}

/* ---------------- Voxel Space Renderer ---------------- */
static void render_voxels(void) {
    static uint8_t  x, s, a, ytop, sy, h, h_sun, ch;
    static int8_t   dx, dy, horizon;
    static uint16_t rx, ry, idx;
    static int16_t  dh, proj, stepx, stepy;

    horizon = (int8_t)(22 + pitch);

    for (x = 0; x < VW; ++x) {
        a = (uint8_t)(yaw - 32u + x);
        dx = sin256[(uint8_t)(a + 64u)];
        dy = sin256[a];
        stepx = (int16_t)dx << 1;               /* ~1.0 cell per step */
        stepy = (int16_t)dy << 1;
        rx = px + stepx + (int16_t)dx;          /* start 1.5 cells ahead */
        ry = py + stepy + (int16_t)dy;

        ytop = VH;

        for (s = 0; s < NSTEPS; ++s) {
            idx = ((uint16_t)((ry >> 8) & 63u) << 6) | ((rx >> 8) & 63u);
            h = hmap[idx];

            /* Project height difference with 2x vertical scale (mul8 >> 7) */
            dh = (int16_t)pz - (int16_t)h;
            if (dh >= 0) {
                ma = (uint8_t)(dh > 255 ? 255 : dh);
                mb = inv_z[s];
                proj = (int16_t)horizon + (int16_t)(mul8() >> 7);
            } else {
                ma = (uint8_t)((-dh) > 255 ? 255 : -dh);
                mb = inv_z[s];
                proj = (int16_t)horizon - (int16_t)(mul8() >> 7);
            }

            if (proj < 0) sy = 0;
            else if (proj >= VH) sy = VH;
            else sy = (uint8_t)proj;

            if (sy < ytop) {
                if (h <= WATER_LVL) {
                    ch = (s < 7) ? 0xF7 : (s < 16) ? '~' : '-';
                } else if (s > 19) {
                    ch = 0xB0;                  /* distant mountain haze */
                } else {
                    /* World-locked NW sunlight shading */
                    h_sun = hmap[(idx - 65u) & 4095u];
                    if (h > 165u) {
                        ch = (h >= h_sun) ? 0xDB : 0xB2;   /* snow peaks */
                    } else if (h > (uint8_t)(h_sun + 4u)) {
                        ch = (s < 12) ? 0xDB : 0xB2;       /* sunlit ridge */
                    } else if ((uint8_t)(h + 4u) < h_sun) {
                        ch = (s < 14) ? 0xB0 : '.';        /* deep shadow */
                    } else {
                        ch = (s < 10) ? 0xB2 : 0xB1;       /* lit slope */
                    }
                }
                span(x, sy, ytop, ch);
                ytop = sy;
                if (ytop == 0) break;
            }

            rx += stepx;
            ry += stepy;
        }

        /* Always clear exposed sky so drones & lasers never leave trails */
        span(x, 0, ytop, ' ');
        vsync_poll();
    }
}

/* ---------------- 3D Sky Drones, Lasers & Guidance ---------------- */
static void spawn_wave(void) {
    uint8_t i, wx, wy, g;
    int8_t  ox, oy;
    for (i = 0; i < MAX_TGTS; ++i) {
        do {
            ox = (int8_t)((rnd() & 31u) - 16);
            oy = (int8_t)((rnd() & 31u) - 16);
        } while (ox > -6 && ox < 6 && oy > -6 && oy < 6);
        wx = (uint8_t)((px >> 8) + ox);
        wy = (uint8_t)((py >> 8) + oy);
        g = world_height(wx, wy);
        tx[i] = wx;
        ty[i] = wy;
        tz[i] = (uint8_t)(g + 16u + (rnd() & 23u));
        if (tz[i] > 215u) tz[i] = 215u;
        talive[i] = 1;
    }
}

static void draw_targets_and_fx(void) {
    uint8_t i, alive = 0;
    int8_t  dx, dy;
    int16_t fwd, right, dz, sx_i, sy_i;
    int8_t  ca = sin256[(uint8_t)(yaw + 64u)];
    int8_t  sa = sin256[yaw];
    uint8_t *p;
    int8_t  horizon = (int8_t)(22 + pitch);

    /* Nearest drone tracking for HUD guidance */
    uint16_t best_d = 0xFFFFu;
    int16_t  best_fwd = 0, best_right = 0, best_sy = 22;

    lock_on = 0;

    for (i = 0; i < MAX_TGTS; ++i) {
        uint16_t d2;
        if (!talive[i]) continue;
        ++alive;

        dx = (int8_t)(tx[i] - (uint8_t)(px >> 8));
        dy = (int8_t)(ty[i] - (uint8_t)(py >> 8));

        /* Rotate into camera space */
        fwd   = ((int16_t)dx * ca + (int16_t)dy * sa) >> 7;
        right = ((int16_t)dy * ca - (int16_t)dx * sa) >> 7;

        d2 = (uint16_t)((int16_t)dx * dx + (int16_t)dy * dy);
        dz = (int16_t)pz - (int16_t)tz[i];

        if (fwd >= 2 && fwd <= 30) {
            sx_i = 32 + (right * 32) / fwd;
            sy_i = (int16_t)horizon + ((dz * 7) / (int16_t)(fwd << 2));

            if (d2 < best_d) {
                best_d = d2; best_fwd = fwd; best_right = right; best_sy = sy_i;
            }

            if (sx_i >= 2 && sx_i < (VW - 2) && sy_i >= 1 && sy_i < (VH - 1)) {
                p = VGA_PTR + rowoff[(uint8_t)sy_i] + (uint8_t)sx_i;
                if (fwd < 11) {
                    p[-2] = '<'; p[-1] = '='; p[0] = 0x0F; p[1] = '='; p[2] = '>';
                } else if (fwd < 18) {
                    p[-1] = '<'; p[0] = 0x0F; p[1] = '>';
                } else {
                    p[-1] = '['; p[0] = '+'; p[1] = ']';
                }

                /* Generous lock-on box around center crosshair (32, 22) */
                if (sx_i >= 28 && sx_i <= 36 && sy_i >= 19 && sy_i <= 25) {
                    lock_on = 1;
                    if (fire_fx == 3) {
                        talive[i] = 0;
                        score += 100u;
                        hit_fx = 5;
                        p[-1] = '*'; p[0] = 0xDB; p[1] = '*';
                    }
                }
            }
        } else if (d2 < best_d) {
            best_d = d2; best_fwd = fwd; best_right = right; best_sy = 22;
        }
    }

    if (!alive) { ++wave; score += 500u; spawn_wave(); }

    /* Center targeting reticle at (32, 22) */
    p = VGA_PTR + rowoff[22] + 32;
    if (hit_fx) {
        p[-2] = '*'; p[-1] = '*'; p[0] = 0x0F; p[1] = '*'; p[2] = '*';
        --hit_fx;
    } else if (lock_on) {
        p[-2] = '>'; p[0] = '+'; p[2] = '<';
    } else {
        p[-2] = '['; p[0] = '+'; p[2] = ']';
    }

    /* Twin converging laser beams */
    if (fire_fx) {
        for (i = 0; i < 11; ++i) {
            VGA_PTR[rowoff[VH - 1 - i] + (uint8_t)(10 + i * 2)] = '/';
            VGA_PTR[rowoff[VH - 1 - i] + (uint8_t)(54 - i * 2)] = '\\';
        }
        --fire_fx;
    }

    /* Row 1 target guidance cue */
    if (lock_on) {
        text(36, 1, "** LOCKED - FIRE B! **  ");
    } else if (best_fwd <= 0) {
        text(36, 1, best_right < 0 ? "TGT BEHIND: << TURN     " : "TGT BEHIND: TURN >>     ");
    } else if (best_right < -(best_fwd >> 2)) {
        text(36, 1, "TGT: << TURN LEFT       ");
    } else if (best_right > (best_fwd >> 2)) {
        text(36, 1, "TGT: TURN RIGHT >>      ");
    } else if (best_sy < 19) {
        text(36, 1, "TGT ABOVE: PITCH UP ^   ");
    } else if (best_sy > 25) {
        text(36, 1, "TGT BELOW: PITCH DN v   ");
    } else {
        text(36, 1, "TGT AHEAD: CLOSE IN     ");
    }
}

static void draw_hud(void) {
    uint8_t x, y, i, h;
    uint8_t *p;
    uint8_t pwx = (uint8_t)(px >> 8);
    uint8_t pwy = (uint8_t)(py >> 8);

    put_u16(20, 0, score);
    put_u16(36, 0, (uint16_t)pz);
    text(50, 0, speed ? "FLY  " : "HOVER");
    VGA_PTR[68] = (uint8_t)('0' + (wave % 10u));

    /* 16x16 live elevation radar (step 2 cells) */
    for (y = 0; y < 16; ++y) {
        p = VGA_PTR + (uint16_t)(5 + y) * 80u + 64;
        for (x = 0; x < 16; ++x) {
            h = hmap[((uint16_t)((pwy - 16u + y * 2u) & 63u) << 6) | ((pwx - 16u + x * 2u) & 63u)];
            p[x] = h <= WATER_LVL ? ' ' : h < 95 ? '.' : h < 145 ? 0xB0 : 0xB2;
        }
    }
    /* Radar blips for drones + player heading arrow */
    p = VGA_PTR + 5u * 80u + 64;
    for (i = 0; i < MAX_TGTS; ++i) {
        int8_t rx, ry;
        if (!talive[i]) continue;
        rx = (int8_t)(tx[i] - pwx) / 2 + 8;
        ry = (int8_t)(ty[i] - pwy) / 2 + 8;
        if (rx >= 0 && rx < 16 && ry >= 0 && ry < 16)
            p[(uint16_t)ry * 80u + (uint8_t)rx] = 0x04;
    }
    i = (uint8_t)(((yaw + 32u) >> 6) & 3u);
    p[8u * 80u + 8u] = i == 0 ? 0x10 : i == 1 ? 0x1F : i == 2 ? 0x11 : 0x1E;
}

static void draw_static_chrome(void) {
    memset(VGA_PTR, ' ', VGA_MEM_SIZE);
    text(1, 0, "VOXEL STRIKE 65");
    text(18, 0, "SC:");
    text(32, 0, "ALT:");
    text(46, 0, "MOD:");
    text(62, 0, "WAVE:");
    text(1, 1, sram_ok ? "64KB QPI SRAM WORLD" : "4KB RAM WORLD");
    text(65, 3, "TERRAIN RADAR");
    text(65, 23, "\x1B\x1A turn 360");
    text(65, 24, "\x18\x19 aim up/dn");
    text(65, 25, "A  fly/climb");
    text(65, 26, "   (rel=hover)");
    text(65, 27, "B  fire laser");
    text(65, 29, "Follow row 1");
    text(65, 30, "to lock & zap");
    text(65, 31, "sky drones!");
    text(1, 47, "================================================================");
    text(1, 48, "  65C02 @ 10MHz  |  256x256 VOXEL ARCHIPELAGO  |  START: PAUSE  ");
}

int main(void) {
    uint8_t i, gnd;
    int8_t  ca, sa;

    for (i = 0; i < VH; ++i) rowoff[i] = (uint16_t)(VY + i) * 80u;
    controller_init(PAD_BANK);
    INT_ENABLE = 0;
    memset(VGA_PTR, ' ', VGA_MEM_SIZE);
    init_world();

    px = 0x2000; py = 0x2000;
    gnd = hmap[((uint16_t)((py >> 8) & 63u) << 6) | ((px >> 8) & 63u)];
    pz = (uint8_t)(gnd + 36u);
    if (pz < 90u) pz = 90u;
    yaw = 0; pitch = 0; speed = 0;
    score = 0; wave = 1; tick = 0;
    spawn_wave();
    draw_static_chrome();

    while (!quit_flag) {
        ++tick;
        read_input();
        if (pause_req) {
            text(20, 22, "    PAUSED - START TO FLY    ");
            pause_req = start_req = 0;
            wait_frame(20);
            while (!start_req && !quit_flag) { read_input(); wait_frame(3); }
            pause_req = start_req = 0;
        }

        /* Hover-gunship controls: UP looks up, DOWN looks down, A thrusts */
        if (pad & PAD_LEFT)  yaw -= 3;
        if (pad & PAD_RIGHT) yaw += 3;
        if (pad & PAD_UP)    { if (pitch <  16) ++pitch; }
        if (pad & PAD_DOWN)  { if (pitch > -12) --pitch; }

        speed = (pad & NES_A) ? 3u : 0u;
        if ((pad & NES_B) && !fire_fx) fire_fx = 3;

        /* Move forward & climb/dive with pitch only while holding A */
        if (speed) {
            ca = sin256[(uint8_t)(yaw + 64u)];
            sa = sin256[yaw];
            px += (int16_t)ca * (int16_t)speed;
            py += (int16_t)sa * (int16_t)speed;
            if (pitch > 2 && pz < 220u) pz += 2;
            else if (pitch < -2 && pz > 50u) pz -= 2;
        }

        stream_chunks();
        gnd = hmap[((uint16_t)((py >> 8) & 63u) << 6) | ((px >> 8) & 63u)];
        if (pz < (uint8_t)(gnd + 18u)) pz = (uint8_t)(gnd + 18u);

        render_voxels();
        draw_targets_and_fx();
        draw_hud();
        wait_frame(FRAME_VS);
    }

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Voxel Strike 65 exited.\n");
    return 0;
}