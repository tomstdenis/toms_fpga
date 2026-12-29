#ifndef TIMMY65_TILE_H
#define TIMMY65_TILE_H

/* Tilemode Engine v2

Changes over v1:
    - Two scan buffers with nets renamed
    - New FG tile attribute array (all 00's would do V1 behaviour)
    - New bits in OAM3 controls compositing
    - FG and SPR layers support new compositing rules controlled by 2 bits
        - 2'b00: copy source to dest
        - 2'b01: 50/50 blend of source/dest
        - 2'b10: Saturated 3.3.2 addition of source (art) to dest (buffer)
        - 2'b11: Saturated 3.3.2 subtraction of source (art) from dest (buffer)

Overview: 8x8 tile + 8x8/16x16 sprite render on a 256x224 surface with 2x pixel doubling
to fill a 512x448 region of a 640x480 VGA scanout.

Specs:
    - vga_clk double-pumped @ 50 MHz (25 MHz dot clock via vga_phase), cpu_clk @ "other"
    - 33x29 tile scrollable + offsetable background (1 byte per tile)
        - tile byte: [5:0] = index (0..63), [6] = X flip, [7] = Y flip
    - 33x29 tile scrollable + offsetable foreground (1 byte per tile)
        - tile byte: [5:0] = index (0..63), [6] = X flip, [7] = Y flip
        - [NEW IN V2] attribute byte: [1:0] = effect { copy=00, 50/50 blend, sat_add, sat_sub=11 }
                                      [7:2] = unused
    - upto 64 HW sprite slots (MAX_SPRITES) supporting both 8x8 and 16x16 sprites across 2 layers
        - sprite OAM bytes (4 bytes per sprite):
            byte 0: [7] = enable, [6:0] = art index (0..127)
            byte 1: [7:0] = X position (-256..255)
            byte 2: [7:0] = Y position (-256..255)
            byte 3: [0]   = size: 0 = 8x8, 1 = 16x16
                    [1]   = X flip
                    [2]   = Y flip
                    [3]   = "X8", 9'th bit of X position (signed)
                    [4]   = "Y8", 9'th bit of Y position (signed)
                    [5]   = layer select: 0 = sprite layer 1 (behind FG), 1 = sprite layer 2 (in front of FG)
                    [7:6] = [NEW in V2] { copy=00, 50/50 blend, sat_add, sat_sub=11 }
    - 20 KB of VRAM (0x0000..0x4FFF):
        - 0x0000..0x0FFF - FG tile art (64 x 8x8 images, 64 bytes each, row-major)
        - 0x1000..0x1FFF - BG tile art (64 x 8x8 images, 64 bytes each, row-major)
        - 0x2000..0x23BC - BG tile map (33 x 29 = 957 bytes, row-major)
        - 0x23BD..0x23FF - [FREE]
        - 0x2400..0x27BC - FG tile map (33 x 29 = 957 bytes, row-major)
        - 0x27BD..0x27FF - [FREE]
        - 0x2800..0x28FF - Sprite OAM data (64 sprites x 4 bytes each)
        - 0x2900         - Layer control byte:
                             [0]   = enable BG tiles
                             [1]   = enable sprites layer 1
                             [2]   = enable FG tiles
                             [3]   = enable sprites layer 2
                             [4]   = (1) sat_add then sat_sub (0 is reverse)
                             [7:5] = unused
        - 0x2901         - BG fine scroll: [2:0] = X scroll (0..7), [5:3] = Y scroll (0..7), [7:6] = unused
        - 0x2902         - BG default color (drawn for transparent BG pixels or when BG is disabled)
        - 0x2903         - BG coarse tile offset X: [5:0] (0..32)
        - 0x2904         - BG coarse tile offset Y: [4:0] (0..28)
        - 0x2905         - FG fine scroll: [2:0] = X scroll (0..7), [5:3] = Y scroll (0..7), [7:6] = unused
        - 0x2906         - FG default color (fetched by FSM, unused on write since FG transparent pixels are skipped)
        - 0x2907         - FG coarse tile offset X: [5:0] (0..32)
        - 0x2908         - FG coarse tile offset Y: [4:0] (0..28)
        - 0x2909         - Full Frame Saturated add 332 vector (8'h00 == NOP)
        - 0x290A         - Full Frame Saturated sub 332 vector (8'h00 == NOP)
        - 0x290B..0x29FF - [FREE]
        - 0x2A00..0x2DBC - [NEW IN V2!] FG tile attribute bytes
        - 0x2DBD..0x2FFF - [FREE]
        - 0x3000..0x4FFF - Sprite art (8 KB: up to 128 x 8x8 sprites, or 32 x 16x16 sprites)
            - Art is addressed at 0x3000 + {oam0[6:0], 6'd0} (any 64-byte alignment)
            - 8x8 sprites occupy 64 contiguous bytes (8 rows x 8 bytes, row-major)
            - 16x16 sprites occupy 256 contiguous bytes (16 rows x 16 bytes, row-major)
            - Note: 16x16 indices 125..127 are not currently wrap-masked and will overrun 0x4FFF
*/

// Transparent pixel color
#define TRANSPARENT_PIXEL       0xE3

// VRAM addresses for the tilemode engine
// only accessible via the TILE_* registers
#define VRAM_FG_TILE_ART        0x0000u // FG tile art
#define VRAM_BG_TILE_ART        0x1000u // BG tile art
#define VRAM_BG_TILE_MAP        0x2000u // BG tile bytes
#define VRAM_FG_TILE_MAP        0x2400u // FG tile bytes
#define VRAM_FG_TILE_ATTR       0x2A00u // FG tile attribute bytes
#define VRAM_SPR_OAM            0x2800u
#define VRAM_LAYER_CTRL         0x2900u
#define VRAM_BG_FINE_SCROLL     0x2901u
#define VRAM_BG_DEF_COLOR       0x2902u
#define VRAM_BG_OFF_X           0x2903u
#define VRAM_BG_OFF_Y           0x2904u
#define VRAM_BG_SAT_ADD         0x2909u // full frame saturated 3.3.2 add vector 
#define VRAM_BG_SAT_SUB         0x290Au // full frame saturated 3.3.2 sub vector
#define VRAM_FG_FINE_SCROLL     0x2905u
#define VRAM_FG_DEF_COLOR       0x2906u
#define VRAM_FG_OFF_X           0x2907u
#define VRAM_FG_OFF_Y           0x2908u
#define VRAM_SPR_ART            0x3000u

/* ============================================================================
 * Tilemode OAM / Tilemap / Control Bit Packing Macros
 * ============================================================================ */

/* OAM Byte 0: [7] enable, [6:0] art index (0..127) */
#define OAM0_ENABLE_MASK        0x80u
#define OAM0_INDEX_MASK         0x7Fu
#define OAM0_PACK(en, idx) \
    ((uint8_t)((((en) ? 1u : 0u) << 7) | ((uint8_t)(idx) & OAM0_INDEX_MASK)))

/* OAM Byte 3:
 *   [0]   size (0 = 8x8, 1 = 16x16)
 *   [1]   X flip
 *   [2]   Y flip
 *   [3]   X8 (9th bit of X position)
 *   [4]   Y8 (9th bit of Y position)
 *   [5]   layer (0 = sprite layer 1, 1 = sprite layer 2)
 *   [7:6] compositing (0=copy, 1=blend, 2=sat add, 3=sat sub)
 */
#define OAM3_SIZE_8X8           0x00u
#define OAM3_SIZE_16X16         0x01u
#define OAM3_FLIP_X             0x02u
#define OAM3_FLIP_Y             0x04u
#define OAM3_X8                 0x08u
#define OAM3_Y8                 0x10u
#define OAM3_LAYER1             0x00u
#define OAM3_LAYER2             0x20u
#define OAM3_COMP_COPY          0x00u
#define OAM3_COMP_BLEND         0x40u
#define OAM3_COMP_SATADD        0x80u
#define OAM3_COMP_SATSUB        0xC0u

#define OAM3_PACK(size16, fx, fy, x8, y8, layer2, comp) \
    ((uint8_t)( \
        (((size16) ? 1u : 0u) << 0) | \
        (((fx)     ? 1u : 0u) << 1) | \
        (((fy)     ? 1u : 0u) << 2) | \
        (((x8)     ? 1u : 0u) << 3) | \
        (((y8)     ? 1u : 0u) << 4) | \
        (((layer2) ? 1u : 0u) << 5) ) | \
        (comp))

/* OAM slot base address helper (64 slots: 0..63, stride 4) */
#define OAM_SLOT_ADDR(slot)     ((uint16_t)(VRAM_SPR_OAM + ((uint16_t)((slot) & 0x3Fu) << 2)))

/* Tilemap entry: [5:0] index (0..63), [6] X flip, [7] Y flip */
#define TILE_IDX_MASK           0x3Fu
#define TILE_FLIP_X             0x40u
#define TILE_FLIP_Y             0x80u
#define TILE_PACK(idx, fx, fy) \
    ((uint8_t)( \
        ((uint8_t)(idx) & TILE_IDX_MASK) | \
        (((fx) ? 1u : 0u) << 6) | \
        (((fy) ? 1u : 0u) << 7) ))

// Tile attribute entry [1:0] compositing
#define TILE_ATTR_COMP_COPY     0x00u
#define TILE_ATTR_COMP_BLEND    0x01u
#define TILE_ATTR_COMP_SATADD   0x02u
#define TILE_ATTR_COMP_SATSUB   0x03u

/* Layer control (VRAM_LAYER_CTRL @ 0x2900) */
#define LAYER_BG_EN             0x01u
#define LAYER_SPR1_EN           0x02u
#define LAYER_FG_EN             0x04u
#define LAYER_SPR2_EN           0x08u
#define LAYER_SAT_ORDER         0x10u // (1) == sat add then sat sub (0 reverse)
#define LAYER_ALL_EN            (LAYER_BG_EN | LAYER_SPR1_EN | LAYER_FG_EN | LAYER_SPR2_EN)

/* Fine scroll (VRAM_BG_FINE_SCROLL / VRAM_FG_FINE_SCROLL): [5:3] Y, [2:0] X */
#define FINE_SCROLL_PACK(x, y) \
    ((uint8_t)((((uint8_t)(y) & 0x07u) << 3) | ((uint8_t)(x) & 0x07u)))

#endif