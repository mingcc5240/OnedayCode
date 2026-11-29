#include "gb.h"

void gb_init_ppu(GB* gb) {
    gb->dmg_palette[0] = 0xFFD0F8E0;
    gb->dmg_palette[1] = 0xFF70C088;
    gb->dmg_palette[2] = 0xFF566834;
    gb->dmg_palette[3] = 0xFF201808;
    gb->ppu_cycles = 0;
    gb->stat_irq_line = 0;
}

// GBC 15비트 RGB555 -> OpenGL GL_RGBA (ABGR8888) 변환
static inline uint32_t gbc_color_to_abgr(const uint8_t* cram, int pal_idx, int color_idx) {
    int offset = (pal_idx * 8) + (color_idx * 2);
    uint16_t raw = (uint16_t)(cram[offset] | (cram[offset + 1] << 8));
    uint32_t r = (raw & 0x1F) << 3;
    uint32_t g = ((raw >> 5) & 0x1F) << 3;
    uint32_t b = ((raw >> 10) & 0x1F) << 3;
    r |= (r >> 5); g |= (g >> 5); b |= (b >> 5); // 5bit -> 8bit 보정
    return 0xFF000000 | (b << 16) | (g << 8) | r;
}

static void render_scanline(GB* gb, int ly) {
    uint8_t lcdc = gb->mem[0xFF40];
    uint8_t scy = gb->mem[0xFF42];
    uint8_t scx = gb->mem[0xFF43];
    uint8_t wy = gb->mem[0xFF4A];
    int wx = (int)gb->mem[0xFF4B] - 7;
    uint8_t bgp = gb->mem[0xFF47];

    // GBC에서는 LCDC Bit 0이 0이면 BG가 꺼지는 게 아니라 스프라이트 우선순위만 해제됨
    bool bg_enable = gb->is_gbc ? true : ((lcdc & 0x01) != 0);
    bool bg_master_prio = (lcdc & 0x01) != 0;
    bool win_enable = ((lcdc & 0x20) != 0) && (ly >= wy);
    bool signed_id = (lcdc & 0x10) == 0;

    uint32_t* line_buf = &gb->framebuffer[ly * GB_WIDTH];

    for (int x = 0; x < GB_WIDTH; x++) {
        gb->bg_priority[x] = 0;
        if (!bg_enable) {
            gb->bg_color_index[x] = 0;
            line_buf[x] = gb->dmg_palette[0];
        }
        else {
            bool using_win = win_enable && (x >= wx);
            uint16_t map_base;
            int px, py;

            if (using_win) {
                map_base = (lcdc & 0x40) ? 0x1C00 : 0x1800; // VRAM 내 오프셋
                px = x - wx;
                py = ly - wy;
            }
            else {
                map_base = (lcdc & 0x08) ? 0x1C00 : 0x1800;
                px = (x + scx) & 0xFF;
                py = (ly + scy) & 0xFF;
            }

            uint16_t map_idx = (uint16_t)(map_base + ((py >> 3) << 5) + (px >> 3));
            uint8_t tile_id = gb->vram[0][map_idx];
            uint8_t attr = gb->is_gbc ? gb->vram[1][map_idx] : 0;

            int vram_bank = (attr >> 3) & 1;
            bool x_flip = (attr & 0x20) != 0;
            bool y_flip = (attr & 0x40) != 0;
            gb->bg_priority[x] = (attr & 0x80) ? 1 : 0;

            uint16_t tile_base = signed_id
                ? (uint16_t)(0x1000 + ((int8_t)tile_id * 16))
                : (uint16_t)(tile_id * 16);

            int tile_y = y_flip ? (7 - (py & 7)) : (py & 7);
            uint8_t b1 = gb->vram[vram_bank][tile_base + (tile_y << 1)];
            uint8_t b2 = gb->vram[vram_bank][tile_base + (tile_y << 1) + 1];

            int bit_idx = x_flip ? (px & 7) : (7 - (px & 7));
            uint8_t color_bit = (uint8_t)((((b2 >> bit_idx) & 1) << 1) | ((b1 >> bit_idx) & 1));
            gb->bg_color_index[x] = color_bit;

            if (gb->is_gbc) {
                line_buf[x] = gbc_color_to_abgr(gb->bg_cram, attr & 0x07, color_bit);
            }
            else {
                uint8_t shade = (bgp >> (color_bit << 1)) & 0x03;
                line_buf[x] = gb->dmg_palette[shade];
            }
        }
    }

    if (lcdc & 0x02) {
        int sprite_height = (lcdc & 0x04) ? 16 : 8;
        uint8_t obp0 = gb->mem[0xFF48];
        uint8_t obp1 = gb->mem[0xFF49];

        for (int i = 39; i >= 0; i--) {
            uint16_t oam_addr = (uint16_t)(0xFE00 + (i << 2));
            int sy = (int)gb->mem[oam_addr] - 16;
            int sx = (int)gb->mem[oam_addr + 1] - 8;
            uint8_t tile_idx = gb->mem[oam_addr + 2];
            uint8_t attr = gb->mem[oam_addr + 3];

            if (ly >= sy && ly < sy + sprite_height) {
                int vram_bank = gb->is_gbc ? ((attr >> 3) & 1) : 0;
                bool x_flip = (attr & 0x20) != 0;
                bool y_flip = (attr & 0x40) != 0;
                bool oam_bg_prio = (attr & 0x80) != 0;

                int line = ly - sy;
                if (y_flip) line = (sprite_height - 1) - line;
                if (sprite_height == 16) tile_idx &= 0xFE;

                uint16_t s_addr = (uint16_t)((tile_idx * 16) + (line << 1));
                uint8_t sb1 = gb->vram[vram_bank][s_addr];
                uint8_t sb2 = gb->vram[vram_bank][s_addr + 1];

                for (int px_off = 0; px_off < 8; px_off++) {
                    int screen_x = sx + px_off;
                    if (screen_x >= 0 && screen_x < GB_WIDTH) {
                        int s_bit = x_flip ? px_off : (7 - px_off);
                        uint8_t s_col = (uint8_t)((((sb2 >> s_bit) & 1) << 1) | ((sb1 >> s_bit) & 1));
                        if (s_col == 0) continue;

                        bool bg_wins = false;
                        if (gb->bg_color_index[screen_x] != 0) {
                            if (gb->is_gbc) {
                                bg_wins = bg_master_prio && (gb->bg_priority[screen_x] || oam_bg_prio);
                            }
                            else {
                                bg_wins = oam_bg_prio;
                            }
                        }

                        if (!bg_wins) {
                            if (gb->is_gbc) {
                                line_buf[screen_x] = gbc_color_to_abgr(gb->obj_cram, attr & 0x07, s_col);
                            }
                            else {
                                uint8_t palette = (attr & 0x10) ? obp1 : obp0;
                                uint8_t s_shade = (palette >> (s_col << 1)) & 0x03;
                                line_buf[screen_x] = gb->dmg_palette[s_shade];
                            }
                        }
                    }
                }
            }
        }
    }
}

void gb_update_ppu(GB* gb, int cycles) {
    uint8_t lcdc = gb->mem[0xFF40];

    if ((lcdc & 0x80) == 0) {
        gb->ppu_cycles = 0;
        gb->mem[0xFF44] = 0;
        gb->mem[0xFF41] = (gb->mem[0xFF41] & 0xFC) | 0x80;
        gb->stat_irq_line = 0;
        return;
    }

    uint8_t prev_mode = gb->mem[0xFF41] & 0x03;
    gb->ppu_cycles += cycles;
    uint8_t ly = gb->mem[0xFF44];

    if (gb->ppu_cycles >= 456) {
        gb->ppu_cycles -= 456;
        ly++;
        if (ly == 144) {
            gb->mem[0xFF0F] |= 0x01; // VBlank IRQ
        }
        else if (ly > 153) {
            ly = 0;
        }
        gb->mem[0xFF44] = ly;
    }

    /*
    // 실기 하드웨어 동작: LY=153은 4사이클 이후 LY=0으로 표시
    if (ly == 153 && gb->ppu_cycles >= 4) {
        gb->mem[0xFF44] = 0;
    } */

    uint8_t mode = 0;
    if (ly >= 144) mode = 1;
    else if (gb->ppu_cycles < 80) mode = 2;
    else if (gb->ppu_cycles < 252) mode = 3;
    else mode = 0;

    // Mode 3 -> Mode 0 (HBlank) 진입 시점에 스캔라인 렌더링 및 HDMA 실행
    if (prev_mode == 3 && mode == 0 && ly < 144) {
        render_scanline(gb, ly);
        if (gb->is_gbc) {
            gb_hdma_hblank(gb);
        }
    }

    uint8_t stat = gb->mem[0xFF41];
    uint8_t lyc = gb->mem[0xFF45];
    uint8_t coincidence = (ly == lyc) ? 0x04 : 0x00;

    stat = (stat & 0xF8) | coincidence | mode | 0x80;
    gb->mem[0xFF41] = stat;

    int irq_cond = 0;
    if (coincidence && (stat & 0x40)) irq_cond = 1;
    if (mode == 2 && (stat & 0x20))   irq_cond = 1;
    if (mode == 1 && (stat & 0x10))   irq_cond = 1;
    if (mode == 0 && (stat & 0x08))   irq_cond = 1;

    if (irq_cond && !gb->stat_irq_line) {
        gb->mem[0xFF0F] |= 0x02;
    }
    gb->stat_irq_line = irq_cond;
}