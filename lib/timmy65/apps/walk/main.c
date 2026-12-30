/* rpg_demo.c - top-down RPG tech demo for the Timmy65 tilemode engine
 *
 *   NES pad on GPIO bank 3:  D-pad walk, B run, A talk, SELECT time of day
 *
 * World: 64x48 metatiles (16x16 px each) = 1024x768 px.
 * The 33x29 hardware tilemaps are used as ring buffers: crossing an 8 px
 * boundary rewrites one column and/or row and bumps the coarse offset.
 * Everything that touches VRAM during play happens right after vblank starts.
 *
 * Compositing (tile engine v2):       FG tiles                 sprites
 *   copy      canopies and roofs                      characters
 *   50/50     canopy/roof you are behind              two ghosts
 *   sat add   light spilling from windows             your lantern
 *   sat sub   tree and house shadows                  drop shadows
 * Lights come on at dusk and night (SELECT).
 */
#include <stdint.h>
#include "timmy65.h"

#ifdef __CC65__
#pragma static-locals(on)
#define IRQ_OFF() __asm__("sei")
#else
#define IRQ_OFF()
#endif

#define PAD_BANK   3
#define MAP_COLS   33
#define MAP_ROWS   29
#define SCREEN_W   256
#define SCREEN_H   224
#define WORLD_MW   64
#define WORLD_MH   48
#define WORLD_TW   (WORLD_MW * 2)
#define WORLD_TH   (WORLD_MH * 2)
#define CAM_MAX_X  (WORLD_MW * 16 - SCREEN_W)
#define CAM_MAX_Y  (WORLD_MH * 16 - SCREEN_H)
#define NPCS       16
#define ACTORS     (NPCS + 1)          /* actor 0 is the player */
#define GHOSTS     2                   /* the last NPCs are ghosts */
/* slots: drop shadows, actors, butterfly, bubble, 4x lantern quadrants */
#define SLOT_ACTOR   ACTORS
#define SLOT_FLY     (ACTORS * 2)
#define SLOT_BUBBLE  (SLOT_FLY + 1)
#define SLOT_LANTERN (SLOT_FLY + 2)
#define OAM_USED     (SLOT_LANTERN + 4)

#define RGB(r, g, b) ((uint8_t)(((r) << 5) | ((g) << 2) | (b)))

/* ------------------------------------------------------------------ art --- */

static uint8_t cloth, cloth_dk, hair;   /* recolored per character */
static uint8_t light = TRANSPARENT_PIXEL, pane = TRANSPARENT_PIXEL;

static uint8_t color(char c)
{
    /* kept out of the switch: with them in it, newer cc65 overflows a branch */
    if (c == 'q') return RGB(1,1,0);   /* amount subtracted for shadows */
    if (c == 'i') return light;        /* amount added by lights */
    if (c == 'j') return pane;

    switch (c) {
    case 'G': return RGB(1,5,1);   case 'g': return RGB(0,4,0);
    case 'l': return RGB(3,6,1);   case 't': return RGB(6,5,1);
    case 's': return RGB(5,4,1);   case 'b': return RGB(0,2,3);
    case 'w': return RGB(3,6,3);   case 'n': return RGB(4,2,0);
    case 'o': return RGB(2,1,0);   case 'd': return RGB(0,2,0);
    case 'e': return RGB(0,3,0);   case 'f': return RGB(1,4,0);
    case 'r': return RGB(6,1,0);   case 'R': return RGB(4,0,0);
    case 'y': return RGB(7,7,0);   case 'W': return RGB(7,7,3);
    case 'a': return RGB(4,4,2);   case 'z': return RGB(2,2,1);
    case 'p': return RGB(7,5,2);   case 'k': return RGB(0,0,0);
    case 'c': return cloth;        case 'C': return cloth_dk;
    case 'h': return hair;
    default:  return TRANSPARENT_PIXEL;
    }
}

enum { BT_GRASS, BT_TUFT, BT_PATH, BT_WATER, BT_FLOWER, BT_TRUNK, BT_WALL,
       BT_DOOR, BT_ROOF, BT_WINDOW, BT_ROCKTOP, BT_ROCKBOT, BT_FOREST, BT_COUNT };

static const char *const bg_art[BT_COUNT][8] = {
 {"GGGGGGGG","GGGGGGGG","GGgGGGGG","GGGGGGGG","GGGGGGGG","GGGGGGgG","GGGGGGGG","GGGGGGGG"},
 {"GGGGGGGG","GGlGGGGG","GlgGlGGG","GGgGgGGG","GGGGGGGG","GGGGGlGG","GGGGlgGl","GGGGGggG"},
 {"tttttttt","ttttsttt","tttttttt","tsttttts","tttttttt","ttttttst","ttsttttt","tttttttt"},
 {"bbbbbbbb","bwwbbbbb","bbbwwbbb","bbbbbbbb","bbbbbbbb","bbbbbwwb","bbbbbbbw","bbbbbbbb"},
 {"GGGGGGGG","GGrGGGGG","GryrGGGG","GGrGGGGG","GGgGGWGG","GGGGWyWG","GGGGGWGG","GGGGGgGG"},
 {"ddddonnn","GGGGonns","GGGGonnn","GGGGonns","GGGGonnn","GGGoonnn","GGoononn","GGGGGGGG"},
 {"ttttttts","ttttttts","ttttttts","ssssssss","tttstttt","tttstttt","tttstttt","ssssssss"},
 {"ttsooooo","ttsonnnn","ttsonnnn","ttsonnnn","ttsonnny","ttsonnnn","ttsonnnn","ssoonnnn"},
 {"rrrRrrrR","rrrRrrrR","RRRRRRRR","rRrrrRrr","rRrrrRrr","RRRRRRRR","rrrRrrrR","oooooooo"},
 {"ttttttts","toooooos","towwbwos","towbbbos","toooooos","tobbwbos","toooooos","ssssssss"},
 {"GGGGGGGG","GGGGGzzz","GGGzzaaa","GGzaaWWa","GzaaWaaa","GzaWaaaa","zaaaaaaa","zaaaaaaa"},
 {"zaaaaaaa","zaaaaaaa","zaaaaaaz","zzaaaaaa","Gzzaaazz","Ggzzzzzz","GGgggggg","GGGGGGGG"},
 {"ddeddddd","deffedde","effeeded","eeeedeff","dedddfee","dddedeed","deffedde","ddeedddd"},
};

/* FT_LIGHT and FT_PANE must stay last and adjacent: rewritten together */
enum { FT_NONE, FT_LEAF_T, FT_LEAF_B, FT_PEAK, FT_ROOTSHADE, FT_SIDESHADE,
       FT_LIGHT, FT_PANE, FT_COUNT };

static const uint8_t fg_attr[FT_COUNT] = {
    TILE_ATTR_COMP_COPY,   TILE_ATTR_COMP_COPY,   TILE_ATTR_COMP_COPY,
    TILE_ATTR_COMP_COPY,   TILE_ATTR_COMP_SATSUB, TILE_ATTR_COMP_SATSUB,
    TILE_ATTR_COMP_SATADD, TILE_ATTR_COMP_COPY
};

static const char *const fg_art[FT_COUNT][8] = {
 {"........","........","........","........","........","........","........","........"},
 {".....ddd","...ddeff","..deffff",".deffffe",".deffeee","deffeeee","deeeeede","deeeeeee"},
 {"deeedeee","deeeeeee","ddeeeeed",".ddeedee",".dddeeed","..dddddd","....dddd","......on"},
 {"........","........",".......o",".....oor","...oorrr",".oorrRrr","orrrrRrr","RRRRRRRR"},
 {"..qqqqqq",".qqqqqqq","..qqqqqq","....qqqq","........","........","........","........"},
 {"qq......","qqqq....","qqqqq...","qqqqqq..","qqqqqq..","qqqqqq..","qqqqqq..","qqqqqq.."},
 {".iiiiii.",".iiiiii.","iiiiiiii","iiiiiiii","iiiiiiii",".iiiiii.","........","........"},
 {"........","........","..jjjjj.","..jjjjj.","........","..jjjjj.","........","........"},
};

enum { CF_DOWN, CF_UP, CF_SIDE, CF_STEP, CF_COUNT };

static const char *const char_art[CF_COUNT][16] = {
 {"................",".....kkkkkk.....","....khhhhhhk....","...khhhhhhhhk...",
  "...khppppppHk...","...kppkppkppk...","...kpppppppppk..","....kppppppk....",
  "...kcccccccck...","..kpcccyycccpk..","..kpkcccccckpk..","....kCCCCCCk....",
  "....kcccccck....","....kook.kook...","....kook..kk....",".....kk........."},
 {"................",".....kkkkkk.....","....khhhhhhk....","...khhhhhhhhk...",
  "...khhhhhhhhk...","...khhhhhhhhk...","...kphhhhhhpk...","....khhhhhhk....",
  "...kcccccccck...","..kpccccccccpk..","..kpkcccccckpk..","....kCCCCCCk....",
  "....kcccccck....","....kook.kook...","....kook..kk....",".....kk........."},
 {"................",".....kkkkkk.....","....khhhhhhk....","...khhhhhhhhk...",
  "...khhhhppppk...","...khhhpppkpk...","...khhpppppppk..","....khppppk.....",
  ".....kcccck.....",".....kccccck....",".....kccppck....",".....kCCCCCk....",
  ".....kccccck....","......kooook....","......kooook....","......kkkkk....."},
 {"................",".....kkkkkk.....","....khhhhhhk....","...khhhhhhhhk...",
  "...khhhhppppk...","...khhhpppkpk...","...khhpppppppk..","....khppppk.....",
  ".....kcccck.....","....kccccccck...","...kpkccccckpk..","....kCCCCCCCk...",
  "...kccck.kccck..","..kook....kook..","..kook.....kook.","...kk.......kk.."},
};

static const char *const fly_art[2][8] = {
 {"........","yy....yy","yWy..yWy","yyykkyyy",".yykkyy.","...kk...","........","........"},
 {"........","........","..y..y..","..yWWy..","..ykky..","...kk...","........","........"},
};
static const char *const shadow_art[8] =
 {"........","........","........","..qqqq..","qqqqqqqq","qqqqqqqq","..qqqq..","........"};
static const char *const bubble_art[8] =
 {".kkkkkk.","kWWWWWWk","kWrWWrWk","krrrrrrk","kWrrrrWk","kWWrrWWk",".kkWWkk.","...kk..."};

/* sprite art units (64 bytes each): 5 palettes x 4 frames x 4 units = 80 */
#define ART_FLY    80
#define ART_BUBBLE 82
#define ART_SHADOW 83
#define ART_LANTERN 84   /* 16x16 quarter circle, 4 units */
static const uint8_t pal_cloth[5]    = { RGB(1,6,0), RGB(1,2,3), RGB(6,0,0), RGB(5,1,2), RGB(7,4,0) };
static const uint8_t pal_cloth_dk[5] = { RGB(0,4,0), RGB(0,1,2), RGB(3,0,0), RGB(3,0,1), RGB(5,2,0) };
static const uint8_t pal_hair[5]     = { RGB(7,6,0), RGB(3,1,0), RGB(1,1,1), RGB(6,3,0), RGB(6,6,3) };

/* ------------------------------------------------------------------ VRAM -- */

static void vram_at(uint16_t addr, uint8_t stride)
{
    TILE_ADDR_STRIDE = stride;
    TILE_ADDR_LO = (uint8_t)addr;
    TILE_ADDR_HI = (uint8_t)(addr >> 8);
}

static void vram_poke(uint16_t addr, uint8_t v) { vram_at(addr, 1); TILE_DATA = v; }

static void upload(const char *const *rows, uint8_t n, uint8_t width)
{
    uint8_t y, x;
    char c;
    for (y = 0; y < n; ++y)
        for (x = 0; x < width; ++x) {
            c = rows[y][x];
            if (c == 'H') c = 'h';
            TILE_DATA = color(c);
        }
}

static void load_art(void)
{
    uint8_t i, p;
    vram_at(VRAM_BG_TILE_ART, 1);
    for (i = 0; i < BT_COUNT; ++i) upload(bg_art[i], 8, 8);
    vram_at(VRAM_FG_TILE_ART, 1);
    for (i = 0; i < FT_COUNT; ++i) upload(fg_art[i], 8, 8);
    vram_at(VRAM_SPR_ART, 1);
    for (p = 0; p < 5; ++p) {
        cloth = pal_cloth[p]; cloth_dk = pal_cloth_dk[p]; hair = pal_hair[p];
        for (i = 0; i < CF_COUNT; ++i) upload(char_art[i], 16, 16);
    }
    upload(fly_art[0], 8, 8);
    upload(fly_art[1], 8, 8);
    upload(bubble_art, 8, 8);
    upload(shadow_art, 8, 8);
    for (p = 0; p < 16; ++p)            /* centre is the bottom right corner */
        for (i = 0; i < 16; ++i) {
            uint16_t d = (uint16_t)(15 - i) * (15 - i) + (uint16_t)(15 - p) * (15 - p);
            TILE_DATA = (d <= 70) ? RGB(2,2,1) : (d <= 230) ? RGB(1,1,0)
                                  : TRANSPARENT_PIXEL;
        }
}

/* ----------------------------------------------------------------- world -- */

enum { M_GRASS, M_TUFT, M_FLOWER, M_PATH, M_WATER, M_CANOPY, M_TRUNK, M_ROCK,
       M_FOREST, M_PEAK, M_ROOF, M_DOOR, M_WINDOW, M_SHADE, M_LIT, M_COUNT };

#define FX TILE_FLIP_X
#define ALL(t) {t, t, t, t}
static const uint8_t meta_bg[M_COUNT][4] = {
    ALL(BT_GRASS),
    {BT_TUFT, BT_GRASS, BT_GRASS, BT_TUFT},
    {BT_GRASS, BT_FLOWER, BT_FLOWER, BT_GRASS},
    ALL(BT_PATH),
    ALL(BT_WATER),
    ALL(BT_GRASS),
    {BT_TRUNK, BT_TRUNK | FX, BT_GRASS, BT_GRASS},
    {BT_ROCKTOP, BT_ROCKTOP | FX, BT_ROCKBOT, BT_ROCKBOT | FX},
    ALL(BT_FOREST),
    ALL(BT_GRASS),
    ALL(BT_ROOF),
    {BT_DOOR, BT_DOOR | FX, BT_DOOR, BT_DOOR | FX},
    {BT_WINDOW, BT_WINDOW, BT_WALL, BT_WALL},
    ALL(BT_GRASS),
    ALL(BT_GRASS),
};
static const uint8_t meta_solid[M_COUNT] = { 0,0,0,0,1,0,1,1,1,0,1,1,1,0,0 };

static uint8_t world[WORLD_MW * WORLD_MH];
#define CELL(x, y) world[((uint16_t)(y) << 6) + (x)]

static uint16_t seed = 0xACE1u;
static uint8_t rnd(void)
{
    seed ^= seed << 7;
    seed ^= seed >> 9;
    seed ^= seed << 8;
    return (uint8_t)seed;
}

static void house(uint8_t x, uint8_t y)
{
    uint8_t i;
    for (i = 0; i < 3; ++i) {
        CELL(x + i, y)     = M_PEAK;
        CELL(x + i, y + 1) = M_ROOF;
        CELL(x + i, y + 2) = (i == 1) ? M_DOOR : M_WINDOW;
        if (i != 1) CELL(x + i, y + 3) = M_LIT;
    }
    CELL(x + 3, y + 1) = M_SHADE;
    CELL(x + 3, y + 2) = M_SHADE;
}

static void build_world(void)
{
    uint8_t x, y, r;
    uint16_t n;

    for (y = 0; y < WORLD_MH; ++y)
        for (x = 0; x < WORLD_MW; ++x) {
            r = rnd();
            if (x == 0 || y == 0 || x == WORLD_MW - 1 || y == WORLD_MH - 1) r = M_FOREST;
            else if (x == 12 || y == 10 || x == 40 || y == 30) r = M_PATH;
            else if (x >= 17 && x <= 25 && y >= 13 && y <= 18) r = M_WATER;
            else r = (r < 24) ? M_TUFT : (r < 34) ? M_FLOWER : M_GRASS;
            CELL(x, y) = r;
        }

    house(6, 6);  house(15, 6);  house(7, 13);
    house(43, 26); house(35, 32);

    for (n = 0; n < 260; ++n) {
        x = 1 + (rnd() & 63) % (WORLD_MW - 2);
        y = 1 + (rnd() & 63) % (WORLD_MH - 3);
        if (CELL(x, y) > M_FLOWER || CELL(x, y + 1) > M_FLOWER) continue;
        if (x >= 9 && x <= 15 && y >= 8 && y <= 12) continue;   /* spawn area */
        if (n & 3) { CELL(x, y) = M_CANOPY; CELL(x, y + 1) = M_TRUNK; }
        else       { CELL(x, y) = M_ROCK; }
    }
}

/* one world tile (8x8 units) for both layers; off-world reads as empty */
static uint8_t tile_fg, tile_attr;
static uint16_t xray;            /* canopy/roof cell drawn see-through, 0 = none */
static uint8_t tile_at(uint8_t tx, uint8_t ty)
{
    static const uint8_t canopy[4] = { FT_LEAF_T, FT_LEAF_T | FX, FT_LEAF_B, FT_LEAF_B | FX };
    uint8_t m, q;
    tile_fg = FT_NONE;
    tile_attr = TILE_ATTR_COMP_COPY;
    if (tx >= WORLD_TW || ty >= WORLD_TH) return BT_FOREST;
    m = CELL(tx >> 1, ty >> 1);
    q = (uint8_t)(((ty & 1) << 1) | (tx & 1));
    if (m == M_CANOPY) tile_fg = canopy[q];
    else if (m == M_PEAK && q >= 2) tile_fg = FT_PEAK;
    else if (m == M_TRUNK && q >= 2) tile_fg = (q & 1) ? FT_ROOTSHADE | FX : FT_ROOTSHADE;
    else if (m == M_SHADE && !(q & 1)) tile_fg = FT_SIDESHADE;
    else if (m == M_WINDOW) tile_fg = (q < 2) ? FT_PANE : FT_LIGHT;
    else if (m == M_LIT && q < 2) tile_fg = FT_LIGHT;

    tile_attr = fg_attr[tile_fg & TILE_IDX_MASK];
    if (xray && xray == ((uint16_t)(ty >> 1) << 6) + (tx >> 1))
        tile_attr = TILE_ATTR_COMP_BLEND;
    return meta_bg[m][q];
}

/* ---------------------------------------------------------------- actors -- */

enum { DIR_DOWN, DIR_UP, DIR_LEFT, DIR_RIGHT };

typedef struct {
    int16_t x, y;                /* world position of sprite top-left */
    uint8_t dir, anim, timer, moving, pal, talk;
} Actor;

static Actor act[ACTORS];
static uint8_t order[ACTORS];    /* draw order, sorted by y */

static uint8_t solid_px(int16_t x, int16_t y)
{
    uint8_t m = CELL((uint8_t)(x >> 4), (uint8_t)(y >> 4));
    uint8_t ox = (uint8_t)x & 15, oy = (uint8_t)y & 15;

    /* trunks only fill the top half of their cell, inset a little */
    if (m == M_TRUNK) return oy < 8 && ox >= 2 && ox <= 13;
    return meta_solid[m];
}

/* move one pixel if the 10x7 "feet" box stays clear of walls and actors */
static uint8_t try_step(uint8_t who, int8_t dx, int8_t dy)
{
    uint8_t i;
    int16_t nx = act[who].x + dx, ny = act[who].y + dy, ex, ey;

    if (solid_px(nx + 3, ny + 9)  || solid_px(nx + 12, ny + 9) ||
        solid_px(nx + 3, ny + 15) || solid_px(nx + 12, ny + 15)) return 0;
    for (i = 0; i < ACTORS; ++i) {
        if (i == who) continue;
        ex = act[i].x - nx; ey = act[i].y - ny;
        if (ex > -10 && ex < 10 && ey > -7 && ey < 7) return 0;
    }
    act[who].x = nx; act[who].y = ny;
    return 1;
}

static const int8_t dir_dx[4] = { 0, 0, -1, 1 };
static const int8_t dir_dy[4] = { 1, -1, 0, 0 };

static void spawn_actors(void)
{
    uint8_t i, x, y;
    act[0].x = 12 * 16; act[0].y = 10 * 16; act[0].pal = 0;
    for (i = 1; i < ACTORS; ++i) {
        do {
            x = 6 + (rnd() & 15); y = 7 + (rnd() & 7);
            act[i].x = x * 16; act[i].y = y * 16;
        } while (CELL(x, y) > M_PATH || !try_step(i, 0, 0));
        act[i].pal = 1 + (i & 3);
        act[i].dir = rnd() & 3;
    }
    for (i = 0; i < ACTORS; ++i) order[i] = i;
}

static void update_player(uint16_t pad)
{
    Actor *p = &act[0];
    uint8_t speed = (pad & NES_BTN_B) ? 2 : 1;
    int8_t dx = 0, dy = 0;

    if (pad & NES_BTN_LEFT)  { dx = -1; p->dir = DIR_LEFT; }
    if (pad & NES_BTN_RIGHT) { dx = 1;  p->dir = DIR_RIGHT; }
    if (pad & NES_BTN_UP)    { dy = -1; p->dir = DIR_UP; }
    if (pad & NES_BTN_DOWN)  { dy = 1;  p->dir = DIR_DOWN; }
    p->moving = (dx || dy);
    if (p->moving) p->anim += speed;
    while (speed--) {
        if (dx) try_step(0, dx, 0);
        if (dy) try_step(0, 0, dy);
    }
}

static void update_npcs(uint8_t frame, uint8_t talk_pressed)
{
    uint8_t i;
    Actor *n, *p = &act[0];
    int16_t fx, fy;

    for (i = 1; i < ACTORS; ++i) {
        n = &act[i];
        if (talk_pressed) {       /* is this NPC just in front of the player? */
            fx = n->x - (p->x + dir_dx[p->dir] * 14);
            fy = n->y - (p->y + dir_dy[p->dir] * 12);
            if (fx > -10 && fx < 10 && fy > -10 && fy < 10) {
                n->talk = 90; n->moving = 0;
                n->dir = p->dir ^ 1;          /* face the player */
            }
        }
        if (n->talk) { --n->talk; continue; }
        if (n->timer == 0) {
            n->timer = 30 + (rnd() & 63);
            n->moving = rnd() & 1;
            n->dir = rnd() & 3;
        }
        --n->timer;
        if (n->moving && (frame & 1)) {
            ++n->anim;
            if (!try_step(i, dir_dx[n->dir], dir_dy[n->dir])) n->timer = 0;
        }
    }
}

/* ------------------------------------------------------------- scrolling -- */

static uint16_t cam_x, cam_y;
static uint8_t cam_tx, cam_ty;          /* world tile at the map origin */
static uint8_t ring_x, ring_y;          /* coarse offset registers      */
static uint8_t col_bg[MAP_ROWS], col_fg[MAP_ROWS], col_at[MAP_ROWS], col_slot, col_dirty;
static uint8_t row_bg[MAP_COLS], row_fg[MAP_COLS], row_at[MAP_COLS], row_slot, row_dirty;

static uint16_t clamp(int16_t v, int16_t hi)
{
    return (v < 0) ? 0 : (v > hi) ? hi : v;
}

/* write 29 tiles down map column `slot`, wrapping at ring_y */
static void put_column(uint16_t base, uint8_t slot, const uint8_t *src)
{
    uint8_t i, r = ring_y;
    vram_at(base + (uint16_t)r * MAP_COLS + slot, MAP_COLS);
    for (i = 0; i < MAP_ROWS; ++i) {
        TILE_DATA = src[i];
        if (++r == MAP_ROWS) { r = 0; vram_at(base + slot, MAP_COLS); }
    }
}

/* write 33 tiles across map row `slot`, wrapping at ring_x */
static void put_row(uint16_t base, uint8_t slot, const uint8_t *src)
{
    uint16_t line = base + (uint16_t)slot * MAP_COLS;
    uint8_t i, c = ring_x;
    vram_at(line + c, 1);
    for (i = 0; i < MAP_COLS; ++i) {
        TILE_DATA = src[i];
        if (++c == MAP_COLS) { c = 0; vram_at(line, 1); }
    }
}

static uint8_t col_ring_y;              /* ring_y in force for the column */

/* outside vblank: work out what the next camera position needs */
static void prepare_scroll(void)
{
    uint8_t ntx, nty, i, wx, wy;

    cam_x = clamp(act[0].x + 8 - SCREEN_W / 2, CAM_MAX_X);
    cam_y = clamp(act[0].y + 8 - SCREEN_H / 2, CAM_MAX_Y);
    ntx = (uint8_t)(cam_x >> 3);
    nty = (uint8_t)(cam_y >> 3);

    col_dirty = (ntx != cam_tx);
    if (col_dirty) {
        if (ntx > cam_tx) {   /* old left column becomes new right column */
            col_slot = ring_x;
            ring_x = (ring_x == MAP_COLS - 1) ? 0 : ring_x + 1;
            wx = ntx + MAP_COLS - 1;
        } else {
            ring_x = ring_x ? ring_x - 1 : MAP_COLS - 1;
            col_slot = ring_x;
            wx = ntx;
        }
        for (i = 0; i < MAP_ROWS; ++i) {
            col_bg[i] = tile_at(wx, cam_ty + i);
            col_fg[i] = tile_fg;
            col_at[i] = tile_attr;
        }
        col_ring_y = ring_y;
        cam_tx = ntx;
    }

    row_dirty = (nty != cam_ty);
    if (row_dirty) {
        if (nty > cam_ty) {
            row_slot = ring_y;
            ring_y = (ring_y == MAP_ROWS - 1) ? 0 : ring_y + 1;
            wy = nty + MAP_ROWS - 1;
        } else {
            ring_y = ring_y ? ring_y - 1 : MAP_ROWS - 1;
            row_slot = ring_y;
            wy = nty;
        }
        for (i = 0; i < MAP_COLS; ++i) {
            row_bg[i] = tile_at(cam_tx + i, wy);
            row_fg[i] = tile_fg;
            row_at[i] = tile_attr;
        }
        cam_ty = nty;
    }
}

/* inside vblank */
static void commit_scroll(void)
{
    uint8_t fine = FINE_SCROLL_PACK(cam_x, cam_y), new_ring_y;

    if (col_dirty) {
        new_ring_y = ring_y;
        ring_y = col_ring_y;
        put_column(VRAM_BG_TILE_MAP, col_slot, col_bg);
        put_column(VRAM_FG_TILE_MAP, col_slot, col_fg);
        put_column(VRAM_FG_TILE_ATTR, col_slot, col_at);
        ring_y = new_ring_y;
    }
    if (row_dirty) {
        put_row(VRAM_BG_TILE_MAP, row_slot, row_bg);
        put_row(VRAM_FG_TILE_MAP, row_slot, row_fg);
        put_row(VRAM_FG_TILE_ATTR, row_slot, row_at);
    }
    vram_poke(VRAM_BG_FINE_SCROLL, fine);
    vram_poke(VRAM_FG_FINE_SCROLL, fine);
    vram_poke(VRAM_BG_OFF_X, ring_x);
    vram_poke(VRAM_FG_OFF_X, ring_x);
    vram_poke(VRAM_BG_OFF_Y, ring_y);
    vram_poke(VRAM_FG_OFF_Y, ring_y);
}

static void fill_screen(void)
{
    uint8_t x, y;
    cam_x = clamp(act[0].x + 8 - SCREEN_W / 2, CAM_MAX_X);
    cam_y = clamp(act[0].y + 8 - SCREEN_H / 2, CAM_MAX_Y);
    cam_tx = (uint8_t)(cam_x >> 3);
    cam_ty = (uint8_t)(cam_y >> 3);
    ring_x = ring_y = 0;
    for (y = 0; y < MAP_ROWS; ++y) {
        for (x = 0; x < MAP_COLS; ++x) {
            row_bg[x] = tile_at(cam_tx + x, cam_ty + y);
            row_fg[x] = tile_fg;
            row_at[x] = tile_attr;
        }
        put_row(VRAM_BG_TILE_MAP, y, row_bg);
        put_row(VRAM_FG_TILE_MAP, y, row_fg);
        put_row(VRAM_FG_TILE_ATTR, y, row_at);
    }
    col_dirty = row_dirty = 0;
    commit_scroll();
}

/* ----------------------------------------------------- see-through, lights -- */

static uint16_t xray_addr[8];
static uint8_t xray_val[8], xray_n;

/* which canopy or roof peak is the player behind? */
static uint16_t find_xray(void)
{
    uint8_t mx = (uint8_t)((act[0].x + 8) >> 4), my = (uint8_t)((act[0].y + 10) >> 4);
    uint8_t m = CELL(mx, my);
    return (m == M_CANOPY || m == M_PEAK) ? ((uint16_t)my << 6) + mx : 0;
}

/* queue attribute rewrites for one cell (call after prepare_scroll) */
static void queue_cell(uint16_t cell)
{
    uint8_t q, tx, ty, dx, dy;
    if (!cell) return;
    for (q = 0; q < 4; ++q) {
        tx = (uint8_t)((cell & 63) << 1) + (q & 1);
        ty = (uint8_t)((cell >> 6) << 1) + (q >> 1);
        dx = tx - cam_tx;
        dy = ty - cam_ty;
        if (dx >= MAP_COLS || dy >= MAP_ROWS) continue;   /* not in the map */
        tile_at(tx, ty);
        xray_addr[xray_n] = VRAM_FG_TILE_ATTR
            + (uint16_t)((ring_y + dy) % MAP_ROWS) * MAP_COLS
            + (ring_x + dx) % MAP_COLS;
        xray_val[xray_n++] = tile_attr;
    }
}

static void commit_xray(void)
{
    uint8_t i;
    for (i = 0; i < xray_n; ++i) vram_poke(xray_addr[i], xray_val[i]);
    xray_n = 0;
}

static uint8_t lights[128];      /* FT_LIGHT and FT_PANE art */

static void prepare_lights(uint8_t t)
{
    uint8_t i, x, y, n = 0;
    light = (t == 0) ? TRANSPARENT_PIXEL : (t == 1) ? RGB(1,1,0) : RGB(3,2,0);
    pane  = (t == 0) ? TRANSPARENT_PIXEL : RGB(7,7,0);   /* opaque glow */
    for (i = FT_LIGHT; i <= FT_PANE; ++i)
        for (y = 0; y < 8; ++y)
            for (x = 0; x < 8; ++x) lights[n++] = color(fg_art[i][y][x]);
}

static void commit_lights(void)
{
    uint8_t i;
    vram_at(VRAM_FG_TILE_ART + FT_LIGHT * 64, 1);
    for (i = 0; i < sizeof lights; ++i) TILE_DATA = lights[i];
}

/* --------------------------------------------------------------- sprites -- */

static uint8_t oam[OAM_USED * 4];

static void set_sprite(uint8_t slot, uint8_t art, int16_t x, int16_t y, uint8_t attr)
{
    uint8_t *o = &oam[slot << 2];
    int16_t sx = x - (int16_t)cam_x, sy = y - (int16_t)cam_y;

    if (sx <= -16 || sx >= SCREEN_W || sy <= -16 || sy >= SCREEN_H) { o[0] = 0; return; }
    if (sx < 0) attr |= OAM3_X8;
    if (sy < 0) attr |= OAM3_Y8;
    o[0] = OAM0_PACK(1, art);
    o[1] = (uint8_t)sx;
    o[2] = (uint8_t)sy;
    o[3] = attr;
}

static void build_sprites(uint8_t frame, uint8_t tod)
{
    uint8_t i, j, k, f, attr, step, bubble = 0;
    Actor *a;
    int16_t fly_x, fly_y;

    for (i = 1; i < ACTORS; ++i) {        /* insertion sort, nearly sorted */
        k = order[i];
        for (j = i; j && act[order[j - 1]].y > act[k].y; --j) order[j] = order[j - 1];
        order[j] = k;
    }
    for (i = 0; i < ACTORS; ++i) {
        a = &act[order[i]];
        step = a->moving && (a->anim & 8);
        attr = OAM3_SIZE_16X16;
        if (a->dir == DIR_DOWN || a->dir == DIR_UP) {
            f = (a->dir == DIR_DOWN) ? CF_DOWN : CF_UP;
            if (step) attr |= OAM3_FLIP_X;
        } else {
            f = step ? CF_STEP : CF_SIDE;
            if (a->dir == DIR_LEFT) attr |= OAM3_FLIP_X;
        }
        if (order[i] >= ACTORS - GHOSTS) {       /* ghosts: blended, no shadow */
            attr |= OAM3_COMP_BLEND;
            oam[i << 2] = 0;
        } else {
            set_sprite(i, ART_SHADOW, a->x + 4, a->y + 11, OAM3_COMP_SATSUB);
        }
        set_sprite(SLOT_ACTOR + i, (uint8_t)((a->pal * CF_COUNT + f) << 2), a->x, a->y, attr);
        if (a->talk) bubble = order[i];
    }

    /* butterfly circles the spawn point, above the tree canopy */
    fly_x = frame & 127;        if (fly_x > 63) fly_x = 127 - fly_x;
    fly_y = (frame + 32) & 127; if (fly_y > 63) fly_y = 127 - fly_y;
    set_sprite(SLOT_FLY, ART_FLY + ((frame >> 3) & 1), 170 + fly_x, 130 + fly_y, OAM3_LAYER2);

    if (bubble)
        set_sprite(SLOT_BUBBLE, ART_BUBBLE, act[bubble].x + 4, act[bubble].y - 9, OAM3_LAYER2);
    else
        oam[SLOT_BUBBLE * 4] = 0;

    /* lantern: one quarter circle mirrored four ways around the player */
    for (i = 0; i < 4; ++i) {
        if (!tod) { oam[(SLOT_LANTERN + i) << 2] = 0; continue; }
        attr = OAM3_SIZE_16X16 | OAM3_LAYER2 | OAM3_COMP_SATADD;
        if (i & 1) attr |= OAM3_FLIP_X;
        if (i & 2) attr |= OAM3_FLIP_Y;
        set_sprite(SLOT_LANTERN + i, ART_LANTERN,
                   act[0].x + ((i & 1) ? 8 : -8), act[0].y + ((i & 2) ? 8 : -8), attr);
    }
}

static void commit_sprites(void)
{
    uint8_t i;
    vram_at(VRAM_SPR_OAM, 1);
    for (i = 0; i < sizeof oam; ++i) TILE_DATA = oam[i];
}

/* ------------------------------------------------------------------ main -- */

static uint8_t water[64];

/* color lookups happen outside vblank; only the 64-byte copy happens inside */
static void prepare_water(uint8_t phase)
{
    uint8_t x, y, i = 0;
    for (y = 0; y < 8; ++y)
        for (x = 0; x < 8; ++x)
            water[i++] = color(bg_art[BT_WATER][y][(x + phase) & 7]);
}

static void commit_water(void)
{
    uint8_t i;
    vram_at(VRAM_BG_TILE_ART + BT_WATER * 64, 1);
    for (i = 0; i < sizeof water; ++i) TILE_DATA = water[i];
}

static void set_time_of_day(uint8_t t)
{
    static const uint8_t add[3] = { 0, RGB(1,0,0), 0 };
    static const uint8_t sub[3] = { 0, RGB(0,1,1), RGB(3,3,0) };
    vram_poke(VRAM_BG_SAT_ADD, add[t]);
    vram_poke(VRAM_BG_SAT_SUB, sub[t]);
}

static void wait_vblank(void)
{
    INT_PENDING = INT_VGA_VSYNC_MASK;                 /* write 1 to clear */
    while (!(INT_PENDING & INT_VGA_VSYNC_MASK)) { }
}

int main(void)
{
    uint16_t pad, prev = 0, pressed;
    uint16_t i;
    uint8_t frame = 0, tod = 0, new_tod;
    uint16_t behind;

    VIDEO_CTRL = VIDEO_CTRL_TILEMODE_MASK | VIDEO_CTRL_DISPLAYOFF_MASK;
    vram_poke(VRAM_LAYER_CTRL, 0);
    vram_at(VRAM_SPR_OAM, 1);
    for (i = 0; i < 256; ++i) TILE_DATA = 0;
    set_time_of_day(0);
    vram_poke(VRAM_BG_DEF_COLOR, 0);

    controller_init(PAD_BANK);
    load_art();
    build_world();
    spawn_actors();
    fill_screen();
    build_sprites(0, 0);
    commit_sprites();

    vram_poke(VRAM_LAYER_CTRL, LAYER_ALL_EN | LAYER_SAT_ORDER);
    VIDEO_CTRL = VIDEO_CTRL_TILEMODE_MASK;

    for (;;) {
        if (UART_STATUS & UART_STATUS_RX_READY) {
            if (UART_DATA == 'q') { 
                VIDEO_CTRL = 0;
                return 0;
            }
        }
        controller_poll_update(PAD_BANK);
        pad = pad1_state;
        pressed = pad & ~prev;
        prev = pad;
        ++frame;

        update_player(pad);
        update_npcs(frame, (pressed & NES_BTN_A) != 0);
        behind = xray;
        xray = find_xray();          /* before streaming new rows/columns */
        prepare_scroll();
        if (xray != behind) { queue_cell(behind); queue_cell(xray); }
        new_tod = 0;

        // SEL+START == quit
        if ((pressed & (NES_BTN_START | NES_BTN_SELECT)) == (NES_BTN_START | NES_BTN_SELECT)) {
            VIDEO_CTRL = 0;
            return 0;
        }

        if (pressed & NES_BTN_SELECT) {
            if (++tod == 3) tod = 0;
            new_tod = 1;
            prepare_lights(tod);
        }
        build_sprites(frame, tod);
        if ((frame & 15) == 0) prepare_water(frame >> 4);

        wait_vblank();
        commit_scroll();             /* most timing-critical first */
        commit_xray();
        commit_sprites();
        if ((frame & 15) == 0) commit_water();
        if (new_tod) {
            set_time_of_day(tod);
            commit_lights();
        }
    }
}