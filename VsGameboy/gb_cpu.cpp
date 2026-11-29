#include "gb.h"

void gb_init_cpu(GB* gb) {
    gb->a = 0x01; gb->f = 0xB0;
    gb->b = 0x00; gb->c = 0x13;
    gb->d = 0x00; gb->e = 0xD8;
    gb->h = 0x01; gb->l = 0x4D;
    gb->sp = 0xFFFE;
    gb->pc = 0x0100;
    gb->ime = false;
    gb->halted = false;
    gb->div_cycles = 0;
    gb->tima_cycles = 0;
    gb->vblank_count = 0;
}

static inline uint8_t fetch_byte(GB* gb) {
    return gb_read(gb, gb->pc++);
}

static inline uint16_t fetch_word(GB* gb) {
    uint8_t lo = fetch_byte(gb);
    uint8_t hi = fetch_byte(gb);
    return (uint16_t)((hi << 8) | lo);
}

static inline uint16_t get_hl(GB* gb) { return (uint16_t)((gb->h << 8) | gb->l); }
static inline void set_hl(GB* gb, uint16_t v) { gb->h = (uint8_t)(v >> 8); gb->l = (uint8_t)(v & 0xFF); }

static inline void push_word(GB* gb, uint16_t v) {
    gb->sp -= 2;
    gb_write(gb, gb->sp, (uint8_t)(v & 0xFF));
    gb_write(gb, gb->sp + 1, (uint8_t)(v >> 8));
}

static inline uint16_t pop_word(GB* gb) {
    uint8_t lo = gb_read(gb, gb->sp);
    uint8_t hi = gb_read(gb, gb->sp + 1);
    gb->sp += 2;
    return (uint16_t)((hi << 8) | lo);
}

static uint8_t get_reg8(GB* gb, int idx) {
    switch (idx) {
        case 0: return gb->b;
        case 1: return gb->c;
        case 2: return gb->d;
        case 3: return gb->e;
        case 4: return gb->h;
        case 5: return gb->l;
        case 6: return gb_read(gb, get_hl(gb));
        case 7: return gb->a;
    }
    return 0;
}

static void set_reg8(GB* gb, int idx, uint8_t val) {
    switch (idx) {
        case 0: gb->b = val; break;
        case 1: gb->c = val; break;
        case 2: gb->d = val; break;
        case 3: gb->e = val; break;
        case 4: gb->h = val; break;
        case 5: gb->l = val; break;
        case 6: gb_write(gb, get_hl(gb), val); break;
        case 7: gb->a = val; break;
    }
}

static void alu_add(GB* gb, uint8_t val, bool carry) {
    int c = (carry && (gb->f & FLAG_C)) ? 1 : 0;
    int res = gb->a + val + c;
    gb->f = 0;
    if ((res & 0xFF) == 0) gb->f |= FLAG_Z;
    if (((gb->a & 0x0F) + (val & 0x0F) + c) > 0x0F) gb->f |= FLAG_H;
    if (res > 0xFF) gb->f |= FLAG_C;
    gb->a = (uint8_t)res;
}

static void alu_sub(GB* gb, uint8_t val, bool carry) {
    int c = (carry && (gb->f & FLAG_C)) ? 1 : 0;
    int res = gb->a - val - c;
    gb->f = FLAG_N;
    if ((res & 0xFF) == 0) gb->f |= FLAG_Z;
    if (((gb->a & 0x0F) - (val & 0x0F) - c) < 0) gb->f |= FLAG_H;
    if (res < 0) gb->f |= FLAG_C;
    gb->a = (uint8_t)res;
}

static void alu_and(GB* gb, uint8_t val) {
    gb->a &= val;
    gb->f = FLAG_H | (gb->a == 0 ? FLAG_Z : 0);
}

static void alu_xor(GB* gb, uint8_t val) {
    gb->a ^= val;
    gb->f = (gb->a == 0 ? FLAG_Z : 0);
}

static void alu_or(GB* gb, uint8_t val) {
    gb->a |= val;
    gb->f = (gb->a == 0 ? FLAG_Z : 0);
}

static void alu_cp(GB* gb, uint8_t val) {
    int res = gb->a - val;
    gb->f = FLAG_N;
    if ((res & 0xFF) == 0) gb->f |= FLAG_Z;
    if (((gb->a & 0x0F) - (val & 0x0F)) < 0) gb->f |= FLAG_H;
    if (res < 0) gb->f |= FLAG_C;
}

static uint8_t alu_inc(GB* gb, uint8_t val) {
    uint8_t res = val + 1;
    gb->f = (gb->f & FLAG_C) | (res == 0 ? FLAG_Z : 0) | (((val & 0x0F) + 1 > 0x0F) ? FLAG_H : 0);
    return res;
}

static uint8_t alu_dec(GB* gb, uint8_t val) {
    uint8_t res = val - 1;
    gb->f = (gb->f & FLAG_C) | FLAG_N | (res == 0 ? FLAG_Z : 0) | (((val & 0x0F) == 0) ? FLAG_H : 0);
    return res;
}

static void add_hl16(GB* gb, uint16_t val) {
    uint16_t hl = get_hl(gb);
    uint32_t res = (uint32_t)hl + val;
    gb->f = (gb->f & FLAG_Z);
    if (((hl & 0x0FFF) + (val & 0x0FFF)) > 0x0FFF) gb->f |= FLAG_H;
    if (res > 0xFFFF) gb->f |= FLAG_C;
    set_hl(gb, (uint16_t)res);
}

static bool check_cond(GB* gb, int cc) {
    switch (cc) {
        case 0: return (gb->f & FLAG_Z) == 0;
        case 1: return (gb->f & FLAG_Z) != 0;
        case 2: return (gb->f & FLAG_C) == 0;
        case 3: return (gb->f & FLAG_C) != 0;
    }
    return false;
}

static int execute_cb(GB* gb, uint8_t cb_op) {
    int group = (cb_op >> 6) & 3;
    int bit_idx = (cb_op >> 3) & 7;
    int reg_idx = cb_op & 7;
    uint8_t val = get_reg8(gb, reg_idx);
    uint8_t res = 0;
    int c_flag = 0;

    switch (group) {
        case 0:
            switch (bit_idx) {
                case 0: c_flag = (val >> 7) & 1; res = (uint8_t)((val << 1) | c_flag); break;
                case 1: c_flag = val & 1; res = (uint8_t)((val >> 1) | (c_flag << 7)); break;
                case 2: c_flag = (val >> 7) & 1; res = (uint8_t)((val << 1) | ((gb->f & FLAG_C) ? 1 : 0)); break;
                case 3: c_flag = val & 1; res = (uint8_t)((val >> 1) | ((gb->f & FLAG_C) ? 0x80 : 0)); break;
                case 4: c_flag = (val >> 7) & 1; res = (uint8_t)(val << 1); break;
                case 5: c_flag = val & 1; res = (uint8_t)((val >> 1) | (val & 0x80)); break;
                case 6: c_flag = 0; res = (uint8_t)(((val & 0x0F) << 4) | ((val >> 4) & 0x0F)); break;
                case 7: c_flag = val & 1; res = (uint8_t)(val >> 1); break;
            }
            gb->f = (res == 0 ? FLAG_Z : 0) | (c_flag ? FLAG_C : 0);
            set_reg8(gb, reg_idx, res);
            return (reg_idx == 6) ? 16 : 8;
        case 1:
            gb->f = (gb->f & FLAG_C) | FLAG_H | ((val & (1 << bit_idx)) == 0 ? FLAG_Z : 0);
            return (reg_idx == 6) ? 12 : 8;
        case 2:
            set_reg8(gb, reg_idx, val & ~(1 << bit_idx));
            return (reg_idx == 6) ? 16 : 8;
        case 3:
            set_reg8(gb, reg_idx, val | (1 << bit_idx));
            return (reg_idx == 6) ? 16 : 8;
    }
    return 8;
}

int gb_step_cpu(GB* gb) {
    //if (gb->halted) return 4;
    // gb_step_cpu() 최상단
    if (gb->halted) {
        gb->halt_cycles += 4;
        return 4;
    }

    uint8_t op = fetch_byte(gb);
    int r1 = (op >> 3) & 7;
    int r2 = op & 7;
    uint16_t w;
    int8_t offset;

    if (op >= 0x40 && op <= 0x7F) {
        if (op == 0x76) { gb->halted = true; return 4; }
        set_reg8(gb, r1, get_reg8(gb, r2));
        return (r1 == 6 || r2 == 6) ? 8 : 4;
    }

    if (op >= 0x80 && op <= 0xBF) {
        uint8_t v = get_reg8(gb, r2);
        switch (r1) {
            case 0: alu_add(gb, v, false); break;
            case 1: alu_add(gb, v, true); break;
            case 2: alu_sub(gb, v, false); break;
            case 3: alu_sub(gb, v, true); break;
            case 4: alu_and(gb, v); break;
            case 5: alu_xor(gb, v); break;
            case 6: alu_or(gb, v); break;
            case 7: alu_cp(gb, v); break;
        }
        return (r2 == 6) ? 8 : 4;
    }

    switch (op) {
        case 0x00: return 4;
        case 0x01: w = fetch_word(gb); gb->b = w >> 8; gb->c = w & 0xFF; return 12;
        case 0x11: w = fetch_word(gb); gb->d = w >> 8; gb->e = w & 0xFF; return 12;
        case 0x21: set_hl(gb, fetch_word(gb)); return 12;
        case 0x31: gb->sp = fetch_word(gb); return 12;

        case 0x02: gb_write(gb, (gb->b << 8) | gb->c, gb->a); return 8;
        case 0x12: gb_write(gb, (gb->d << 8) | gb->e, gb->a); return 8;
        case 0x22: w = get_hl(gb); gb_write(gb, w, gb->a); set_hl(gb, w + 1); return 8;
        case 0x32: w = get_hl(gb); gb_write(gb, w, gb->a); set_hl(gb, w - 1); return 8;
        case 0x0A: gb->a = gb_read(gb, (gb->b << 8) | gb->c); return 8;
        case 0x1A: gb->a = gb_read(gb, (gb->d << 8) | gb->e); return 8;
        case 0x2A: w = get_hl(gb); gb->a = gb_read(gb, w); set_hl(gb, w + 1); return 8;
        case 0x3A: w = get_hl(gb); gb->a = gb_read(gb, w); set_hl(gb, w - 1); return 8;

        case 0x03: w = ((gb->b << 8) | gb->c) + 1; gb->b = w >> 8; gb->c = w & 0xFF; return 8;
        case 0x13: w = ((gb->d << 8) | gb->e) + 1; gb->d = w >> 8; gb->e = w & 0xFF; return 8;
        case 0x23: set_hl(gb, get_hl(gb) + 1); return 8;
        case 0x33: gb->sp++; return 8;
        case 0x0B: w = ((gb->b << 8) | gb->c) - 1; gb->b = w >> 8; gb->c = w & 0xFF; return 8;
        case 0x1B: w = ((gb->d << 8) | gb->e) - 1; gb->d = w >> 8; gb->e = w & 0xFF; return 8;
        case 0x2B: set_hl(gb, get_hl(gb) - 1); return 8;
        case 0x3B: gb->sp--; return 8;

        case 0x04: case 0x0C: case 0x14: case 0x1C: case 0x24: case 0x2C: case 0x34: case 0x3C:
            set_reg8(gb, r1, alu_inc(gb, get_reg8(gb, r1))); return (r1 == 6) ? 12 : 4;
        case 0x05: case 0x0D: case 0x15: case 0x1D: case 0x25: case 0x2D: case 0x35: case 0x3D:
            set_reg8(gb, r1, alu_dec(gb, get_reg8(gb, r1))); return (r1 == 6) ? 12 : 4;
        case 0x06: case 0x0E: case 0x16: case 0x1E: case 0x26: case 0x2E: case 0x36: case 0x3E:
            set_reg8(gb, r1, fetch_byte(gb)); return (r1 == 6) ? 12 : 8;

        case 0x07: { int c = (gb->a >> 7) & 1; gb->a = (gb->a << 1) | c; gb->f = c ? FLAG_C : 0; return 4; }
        case 0x0F: { int c = gb->a & 1; gb->a = (gb->a >> 1) | (c << 7); gb->f = c ? FLAG_C : 0; return 4; }
        case 0x17: { int c = (gb->a >> 7) & 1; gb->a = (gb->a << 1) | ((gb->f & FLAG_C) ? 1 : 0); gb->f = c ? FLAG_C : 0; return 4; }
        case 0x1F: { int c = gb->a & 1; gb->a = (gb->a >> 1) | ((gb->f & FLAG_C) ? 0x80 : 0); gb->f = c ? FLAG_C : 0; return 4; }

        case 0x09: add_hl16(gb, (gb->b << 8) | gb->c); return 8;
        case 0x19: add_hl16(gb, (gb->d << 8) | gb->e); return 8;
        case 0x29: add_hl16(gb, get_hl(gb)); return 8;
        case 0x39: add_hl16(gb, gb->sp); return 8;

        case 0x08: w = fetch_word(gb); gb_write(gb, w, gb->sp & 0xFF); gb_write(gb, w + 1, gb->sp >> 8); return 20;
        case 0x10:
            fetch_byte(gb);
            if (gb->is_gbc && gb->speed_switch_req) {
                gb->double_speed = !gb->double_speed;
                gb->speed_switch_req = false;
            }
            return 4;
        case 0x27: {
            uint8_t adjust = 0;
            if (!(gb->f & FLAG_N)) {
                if ((gb->f & FLAG_H) || (gb->a & 0x0F) > 9) adjust |= 0x06;
                if ((gb->f & FLAG_C) || gb->a > 0x99) { adjust |= 0x60; gb->f |= FLAG_C; }
                gb->a += adjust;
            } else {
                if (gb->f & FLAG_H) adjust |= 0x06;
                if (gb->f & FLAG_C) adjust |= 0x60;
                gb->a -= adjust;
            }
            gb->f &= ~(FLAG_Z | FLAG_H);
            if (gb->a == 0) gb->f |= FLAG_Z;
            return 4;
        }
        case 0x2F: gb->a = ~gb->a; gb->f |= (FLAG_N | FLAG_H); return 4;
        case 0x37: gb->f = (gb->f & FLAG_Z) | FLAG_C; return 4;
        case 0x3F: gb->f = (gb->f & FLAG_Z) | ((gb->f ^ FLAG_C) & FLAG_C); return 4;

        case 0x18: offset = (int8_t)fetch_byte(gb); gb->pc += offset; return 12;
        case 0x20: case 0x28: case 0x30: case 0x38:
            offset = (int8_t)fetch_byte(gb);
            if (check_cond(gb, (op >> 3) & 3)) { gb->pc += offset; return 12; }
            return 8;

        case 0xC3: gb->pc = fetch_word(gb); return 16;
        case 0xE9: gb->pc = get_hl(gb); return 4;
        case 0xC2: case 0xCA: case 0xD2: case 0xDA:
            w = fetch_word(gb);
            if (check_cond(gb, (op >> 3) & 3)) { gb->pc = w; return 16; }
            return 12;

        case 0xCD: w = fetch_word(gb); push_word(gb, gb->pc); gb->pc = w; return 24;
        case 0xC4: case 0xCC: case 0xD4: case 0xDC:
            w = fetch_word(gb);
            if (check_cond(gb, (op >> 3) & 3)) { push_word(gb, gb->pc); gb->pc = w; return 24; }
            return 12;

        case 0xC9: gb->pc = pop_word(gb); return 16;
        case 0xD9: gb->pc = pop_word(gb); gb->ime = true; return 16;
        case 0xC0: case 0xC8: case 0xD0: case 0xD8:
            if (check_cond(gb, (op >> 3) & 3)) { gb->pc = pop_word(gb); return 20; }
            return 8;

        case 0xC7: case 0xCF: case 0xD7: case 0xDF: case 0xE7: case 0xEF: case 0xF7: case 0xFF:
            push_word(gb, gb->pc); gb->pc = op & 0x38; return 16;

        case 0xC5: push_word(gb, (gb->b << 8) | gb->c); return 16;
        case 0xD5: push_word(gb, (gb->d << 8) | gb->e); return 16;
        case 0xE5: push_word(gb, get_hl(gb)); return 16;
        case 0xF5: push_word(gb, (gb->a << 8) | (gb->f & 0xF0)); return 16;
        case 0xC1: w = pop_word(gb); gb->b = w >> 8; gb->c = w & 0xFF; return 12;
        case 0xD1: w = pop_word(gb); gb->d = w >> 8; gb->e = w & 0xFF; return 12;
        case 0xE1: set_hl(gb, pop_word(gb)); return 12;
        case 0xF1: w = pop_word(gb); gb->a = w >> 8; gb->f = w & 0xF0; return 12;

        case 0xC6: alu_add(gb, fetch_byte(gb), false); return 8;
        case 0xCE: alu_add(gb, fetch_byte(gb), true); return 8;
        case 0xD6: alu_sub(gb, fetch_byte(gb), false); return 8;
        case 0xDE: alu_sub(gb, fetch_byte(gb), true); return 8;
        case 0xE6: alu_and(gb, fetch_byte(gb)); return 8;
        case 0xEE: alu_xor(gb, fetch_byte(gb)); return 8;
        case 0xF6: alu_or(gb, fetch_byte(gb)); return 8;
        case 0xFE: alu_cp(gb, fetch_byte(gb)); return 8;

        case 0xE0: gb_write(gb, 0xFF00 + fetch_byte(gb), gb->a); return 12;
        case 0xF0: gb->a = gb_read(gb, 0xFF00 + fetch_byte(gb)); return 12;
        case 0xE2: gb_write(gb, 0xFF00 + gb->c, gb->a); return 8;
        case 0xF2: gb->a = gb_read(gb, 0xFF00 + gb->c); return 8;
            // gb_step_cpu() 내부 case 0xFB: 수정
        
        case 0xEA: gb_write(gb, fetch_word(gb), gb->a); return 16;
        case 0xFA: gb->a = gb_read(gb, fetch_word(gb)); return 16;

        case 0xE8:
            offset = (int8_t)fetch_byte(gb);
            gb->f = 0;
            if (((gb->sp & 0x0F) + (offset & 0x0F)) > 0x0F) gb->f |= FLAG_H;
            if (((gb->sp & 0xFF) + (offset & 0xFF)) > 0xFF) gb->f |= FLAG_C;
            gb->sp += offset;
            return 16;
        case 0xF8:
            offset = (int8_t)fetch_byte(gb);
            gb->f = 0;
            if (((gb->sp & 0x0F) + (offset & 0x0F)) > 0x0F) gb->f |= FLAG_H;
            if (((gb->sp & 0xFF) + (offset & 0xFF)) > 0xFF) gb->f |= FLAG_C;
            set_hl(gb, gb->sp + offset);
            return 12;
        case 0xF9: gb->sp = get_hl(gb); return 8;
        case 0xF3: gb->ime = false; gb->ime_scheduled = false; return 4;
        case 0xFB: gb->ime_scheduled = true; return 4; // 즉시 켜지 않고 예약
        //case 0xF3: gb->ime = false; return 4;
        //case 0xFB: gb->ime = true; return 4;
        case 0xCB: return execute_cb(gb, fetch_byte(gb));
    }
    return 4;
}

void gb_update_timers(GB* gb, int cycles) {
    gb->div_cycles += cycles;
    while (gb->div_cycles >= 256) {
        gb->div_cycles -= 256;
        gb->mem[0xFF04]++;
    }

    uint8_t tac = gb->mem[0xFF07];
    if (tac & 0x04) {
        static const int freqs[4] = { 1024, 16, 64, 256 };
        int freq_cycles = freqs[tac & 0x03];
        gb->tima_cycles += cycles;
        while (gb->tima_cycles >= freq_cycles) {
            gb->tima_cycles -= freq_cycles;
            if (gb->mem[0xFF05] == 0xFF) {
                gb->mem[0xFF05] = gb->mem[0xFF06];
                gb->mem[0xFF0F] |= 0x04;
            } else {
                gb->mem[0xFF05]++;
            }
        }
    }
}

int gb_handle_interrupts(GB* gb) {
    uint8_t fired = gb->mem[0xFFFF] & gb->mem[0xFF0F] & 0x1F;
    if (fired) {
        gb->halted = false;
        if (gb->ime) {
            for (int i = 0; i < 5; i++) {
                uint8_t mask = (uint8_t)(1 << i);
                if (fired & mask) {
                    if (i == 0) gb->vblank_count++;
                    if (i == 1) gb->stat_irq_count++;
                    gb->ime = false;
                    gb->ime_scheduled = false;
                    gb->mem[0xFF0F] &= ~mask;
                    push_word(gb, gb->pc);
                    gb->pc = (uint16_t)(0x0040 + (i * 8));
                    return 20; // 인터럽트 진입 20사이클 반환
                }
            }
        }
    }

    if (gb->ime_scheduled) {
        gb->ime = true;
        gb->ime_scheduled = false;
    }
    return 0;
}