#define _CRT_SECURE_NO_WARNINGS
#include "gb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// RTC 시간 갱신 (실제 시스템 시간 기반)
static void update_rtc(GB* gb) {
    if (!gb->has_rtc) return;
    // DH Bit 6 (Halt)가 세트되어 있으면 시계 정지
    if (gb->rtc_regs[4] & 0x40) {
        gb->rtc_last_time = (int64_t)time(NULL);
        return;
    }

    int64_t now = (int64_t)time(NULL);
    int64_t diff = now - gb->rtc_last_time;
    if (diff <= 0) return;
    gb->rtc_last_time = now;

    int64_t sec = gb->rtc_regs[0] + diff;
    gb->rtc_regs[0] = (uint8_t)(sec % 60);

    int64_t min = gb->rtc_regs[1] + (sec / 60);
    gb->rtc_regs[1] = (uint8_t)(min % 60);

    int64_t hour = gb->rtc_regs[2] + (min / 60);
    gb->rtc_regs[2] = (uint8_t)(hour % 24);

    int64_t days = ((gb->rtc_regs[4] & 0x01) << 8) | gb->rtc_regs[3];
    days += (hour / 24);

    if (days > 511) {
        gb->rtc_regs[4] |= 0x80; // Day Counter Carry (오버플로우)
        days %= 512;
    }
    gb->rtc_regs[3] = (uint8_t)(days & 0xFF);
    gb->rtc_regs[4] = (uint8_t)((gb->rtc_regs[4] & 0xFE) | ((days >> 8) & 0x01));
}

static void make_sav_path(char* dst, size_t dst_size, const char* rom_path) {
    snprintf(dst, dst_size, "%s", rom_path);
    char* dot = strrchr(dst, '.');
    if (dot && (strcmp(dot, ".gb") == 0 || strcmp(dot, ".gbc") == 0 ||
        strcmp(dot, ".GB") == 0 || strcmp(dot, ".GBC") == 0)) {
        strcpy(dot, ".sav");
    }
    else {
        strncat(dst, ".sav", dst_size - strlen(dst) - 1);
    }
}

void gb_save_ram(GB* gb) {
    if (!gb->has_battery || !gb->eram || gb->eram_size == 0) return;
    FILE* f = fopen(gb->sav_path, "wb");
    if (!f) return;
    fwrite(gb->eram, 1, gb->eram_size, f);
    if (gb->has_rtc) {
        update_rtc(gb);
        fwrite(gb->rtc_regs, 1, sizeof(gb->rtc_regs), f);
        fwrite(&gb->rtc_last_time, 1, sizeof(gb->rtc_last_time), f);
    }
    fclose(f);
}

static void gb_load_ram(GB* gb) {
    if (!gb->has_battery || !gb->eram || gb->eram_size == 0) return;
    FILE* f = fopen(gb->sav_path, "rb");
    if (!f) return;
    fread(gb->eram, 1, gb->eram_size, f);
    if (gb->has_rtc) {
        if (fread(gb->rtc_regs, 1, sizeof(gb->rtc_regs), f) == sizeof(gb->rtc_regs) &&
            fread(&gb->rtc_last_time, 1, sizeof(gb->rtc_last_time), f) == sizeof(gb->rtc_last_time)) {
            update_rtc(gb);
        }
    }
    fclose(f);
}

bool gb_load_rom(GB* gb, const char* filename) {
    FILE* f = fopen(filename, "rb");
    if (!f) {
        fprintf(stderr, "ROM 파일을 찾을 수 없습니다: %s\n", filename);
        return false;
    }

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0) {
        fclose(f);
        return false;
    }

    gb->rom = (uint8_t*)malloc((size_t)size);
    if (!gb->rom) {
        fclose(f);
        return false;
    }
    fread(gb->rom, 1, (size_t)size, f);
    fclose(f);
    gb->rom_size = (size_t)size;

    // 카트리지 헤더 파싱 (0x0147: MBC 타입, 0x0149: RAM 크기)
    gb->mbc_type = (size > 0x0147) ? gb->rom[0x0147] : 0x00;
    uint8_t ram_code = (size > 0x0149) ? gb->rom[0x0149] : 0x00;

    gb->mbc_mode = MBC_NONE;
    gb->has_battery = false;
    gb->has_rtc = false;

    switch (gb->mbc_type) {
    case 0x00: case 0x08: gb->mbc_mode = MBC_NONE; break;
    case 0x09: gb->mbc_mode = MBC_NONE; gb->has_battery = true; break;

    case 0x01: case 0x02: gb->mbc_mode = MBC_1; break;
    case 0x03: gb->mbc_mode = MBC_1; gb->has_battery = true; break;

    case 0x05: gb->mbc_mode = MBC_2; break;
    case 0x06: gb->mbc_mode = MBC_2; gb->has_battery = true; break;

    case 0x0F: gb->mbc_mode = MBC_3; gb->has_battery = true; gb->has_rtc = true; break;
    case 0x10: gb->mbc_mode = MBC_3; gb->has_battery = true; gb->has_rtc = true; break;
    case 0x11: case 0x12: gb->mbc_mode = MBC_3; break;
    case 0x13: gb->mbc_mode = MBC_3; gb->has_battery = true; break;

    case 0x19: case 0x1A: case 0x1C: case 0x1D: gb->mbc_mode = MBC_5; break;
    case 0x1B: case 0x1E: gb->mbc_mode = MBC_5; gb->has_battery = true; break;
    }

    // 외부 RAM 크기 결정
    static const size_t ram_sizes[6] = { 0, 2048, 8192, 32768, 131072, 65536 };
    if (gb->mbc_mode == MBC_2) {
        gb->eram_size = 512; // MBC2 내장 512x4bit RAM
    }
    else if (ram_code < 6) {
        gb->eram_size = ram_sizes[ram_code];
    }
    else {
        gb->eram_size = 0;
    }

    if (gb->eram_size > 0) {
        gb->eram = (uint8_t*)calloc(1, gb->eram_size);
    }

    // MBC 초기 상태
    gb->ram_enable = false;
    gb->rom_bank = 1;
    gb->ram_bank = 0;
    gb->mbc1_banking_mode = 0;
    gb->mbc1_rom_bank_low = 1;
    gb->mbc1_rom_bank_high = 0;
    gb->rtc_last_time = (int64_t)time(NULL);
    gb->rtc_latch_state = 0;

    make_sav_path(gb->sav_path, sizeof(gb->sav_path), filename);
    gb_load_ram(gb);

    memset(gb->mem, 0, sizeof(gb->mem));

    // GBC 여부 판별 (0x0143: 0x80 = DMG/GBC 겸용, 0xC0 = GBC 전용)
    uint8_t cgb_flag = (gb->rom_size > 0x0143) ? gb->rom[0x0143] : 0x00;
    gb->is_gbc = (cgb_flag == 0x80 || cgb_flag == 0xC0);

    memset(gb->vram, 0, sizeof(gb->vram));
    memset(gb->wram, 0, sizeof(gb->wram));
    memset(gb->bg_cram, 0xFF, sizeof(gb->bg_cram)); // 초기 흰색
    memset(gb->obj_cram, 0xFF, sizeof(gb->obj_cram));
    gb->vram_bank = 0;
    gb->wram_bank = 1;
    gb->bcps = 0;
    gb->ocps = 0;
    gb->hdma_src = 0;
    gb->hdma_dst = 0;
    gb->hdma_len = 0;
    gb->hdma_active = false;
    gb->double_speed = false;
    gb->speed_switch_req = false;

    // GBC 하드웨어 식별값 (부트롬 종료 시 A = 0x11)
    if (gb->is_gbc) {
        gb->a = 0x11;
    }
    gb->joypad_state = 0xFF;
    gb->joypad_select = 0x30;

    // 부트롬 스킵 후 초기 하드웨어 레지스터 세팅
    gb->mem[0xFF40] = 0x91; // LCDC
    gb->mem[0xFF41] = 0x85; // STAT
    gb->mem[0xFF45] = 0x00; // LYC
    gb->mem[0xFF47] = 0xFC; // BGP
    gb->mem[0xFF48] = 0xFF; // OBP0
    gb->mem[0xFF49] = 0xFF; // OBP1
    gb->mem[0xFF24] = 0x77; // NR50
    gb->mem[0xFF25] = 0xF3; // NR51
    gb->mem[0xFF26] = 0xF1; // NR52
    gb->mem[0xFFFF] = 0x00; // IE

    return true;
}

void gb_free_rom(GB* gb) {
    gb_save_ram(gb);
    if (gb->rom) { free(gb->rom);  gb->rom = NULL; }
    if (gb->eram) { free(gb->eram); gb->eram = NULL; }
}

uint8_t gb_read(GB* gb, uint16_t addr) {
    // 1) ROM Bank 0 (0x0000 ~ 0x3FFF)
    if (addr < 0x4000) {
        size_t bank = 0;
        if (gb->mbc_mode == MBC_1 && gb->mbc1_banking_mode == 1) {
            bank = (size_t)(gb->mbc1_rom_bank_high << 5);
        }
        size_t num_banks = gb->rom_size / 0x4000;
        if (num_banks > 0) bank %= num_banks;
        size_t offset = bank * 0x4000 + addr;
        return (offset < gb->rom_size) ? gb->rom[offset] : 0xFF;
    }

    // 2) Switchable ROM Bank (0x4000 ~ 0x7FFF)
    if (addr < 0x8000) {
        size_t bank = (size_t)gb->rom_bank;
        if (gb->mbc_mode == MBC_1) {
            bank = (size_t)((gb->mbc1_rom_bank_high << 5) | gb->mbc1_rom_bank_low);
        }
        else if (gb->mbc_mode == MBC_NONE) {
            bank = 1;
        }
        size_t num_banks = gb->rom_size / 0x4000;
        if (num_banks > 0) bank %= num_banks;
        size_t offset = bank * 0x4000 + (addr - 0x4000);
        return (offset < gb->rom_size) ? gb->rom[offset] : 0xFF;
    }

    // 4) VRAM (0x8000 ~ 0x9FFF)
    if (addr >= 0x8000 && addr < 0xA000) {
        return gb->vram[gb->vram_bank][addr - 0x8000];
    }

    // 5) WRAM Bank 0 (0xC000 ~ 0xCFFF) & Switchable Bank 1~7 (0xD000 ~ 0xDFFF)
    if (addr >= 0xC000 && addr < 0xD000) {
        return gb->wram[0][addr - 0xC000];
    }
    if (addr >= 0xD000 && addr < 0xE000) {
        return gb->wram[gb->wram_bank][addr - 0xD000];
    }

    // Echo RAM (기존 코드 대체)
    if (addr >= 0xE000 && addr <= 0xFDFF) {
        return gb_read(gb, addr - 0x2000);
    }

    // 3) External RAM / RTC (0xA000 ~ 0xBFFF)
    if (addr >= 0xA000 && addr < 0xC000) {
        if (!gb->ram_enable) return 0xFF;

        if (gb->mbc_mode == MBC_2) {
            return (gb->eram[addr & 0x01FF] & 0x0F) | 0xF0;
        }
        if (gb->mbc_mode == MBC_3 && gb->ram_bank >= 0x08 && gb->ram_bank <= 0x0C) {
            return gb->rtc_latched[gb->ram_bank - 0x08];
        }
        if (!gb->eram || gb->eram_size == 0) return 0xFF;

        size_t bank = 0;
        if (gb->mbc_mode == MBC_1) {
            bank = (gb->mbc1_banking_mode == 1) ? (size_t)gb->mbc1_rom_bank_high : 0;
        }
        else if (gb->mbc_mode == MBC_3) {
            bank = (size_t)(gb->ram_bank & 0x03);
        }
        else if (gb->mbc_mode == MBC_5) {
            bank = (size_t)(gb->ram_bank & 0x0F);
        }
        size_t offset = (bank * 0x2000 + (addr - 0xA000)) % gb->eram_size;
        return gb->eram[offset];
    }

    // GBC I/O 레지스터 읽기
    if (gb->is_gbc) {
        if (addr == 0xFF4D) {
            return (uint8_t)((gb->double_speed ? 0x80 : 0x00) | (gb->speed_switch_req ? 0x01 : 0x00) | 0x7E);
        }
        if (addr == 0xFF4F) return (uint8_t)(gb->vram_bank | 0xFE);
        if (addr == 0xFF55) return gb->hdma_active ? (uint8_t)(gb->hdma_len - 1) : 0xFF;
        if (addr == 0xFF68) return gb->bcps;
        if (addr == 0xFF69) return gb->bg_cram[gb->bcps & 0x3F];
        if (addr == 0xFF6A) return gb->ocps;
        if (addr == 0xFF6B) return gb->obj_cram[gb->ocps & 0x3F];
        if (addr == 0xFF70) return (uint8_t)(gb->wram_bank | 0xF8);
    }

    if (addr == 0xFF00) {
        uint8_t res = gb->joypad_select | 0xC0;
        if ((gb->joypad_select & 0x10) == 0) {
            res |= (gb->joypad_state >> 4) & 0x0F;
        }
        else if ((gb->joypad_select & 0x20) == 0) {
            res |= gb->joypad_state & 0x0F;
        }
        else {
            res |= 0x0F;
        }
        return res;
    }

    return gb->mem[addr];
}

void gb_hdma_hblank(GB* gb) {
    if (!gb->hdma_active) return;

    // HBlank 진입 시 16바이트 전송
    for (int i = 0; i < 16; i++) {
        uint8_t data = gb_read(gb, gb->hdma_src++);
        gb->vram[gb->vram_bank][(gb->hdma_dst++) & 0x1FFF] = data;
    }

    gb->hdma_len--;
    if (gb->hdma_len <= 0) {
        gb->hdma_active = false;
        gb->mem[0xFF55] = 0xFF;
    }
    else {
        gb->mem[0xFF55] = (uint8_t)(gb->hdma_len - 1);
    }
}

void gb_write(GB* gb, uint16_t addr, uint8_t val) {
    // 1) MBC 컨트롤 레지스터 (0x0000 ~ 0x7FFF)
    if (addr < 0x8000) {
        switch (gb->mbc_mode) {
        case MBC_1:
            if (addr < 0x2000) {
                gb->ram_enable = ((val & 0x0F) == 0x0A);
            }
            else if (addr < 0x4000) {
                gb->mbc1_rom_bank_low = val & 0x1F;
                if (gb->mbc1_rom_bank_low == 0) gb->mbc1_rom_bank_low = 1;
            }
            else if (addr < 0x6000) {
                gb->mbc1_rom_bank_high = val & 0x03;
            }
            else {
                gb->mbc1_banking_mode = val & 0x01;
            }
            break;

        case MBC_2:
            if (addr < 0x4000) {
                if ((addr & 0x0100) == 0) {
                    gb->ram_enable = ((val & 0x0F) == 0x0A);
                }
                else {
                    gb->rom_bank = val & 0x0F;
                    if (gb->rom_bank == 0) gb->rom_bank = 1;
                }
            }
            break;

        case MBC_3:
            if (addr < 0x2000) {
                gb->ram_enable = ((val & 0x0F) == 0x0A);
            }
            else if (addr < 0x4000) {
                gb->rom_bank = val & 0x7F;
                if (gb->rom_bank == 0) gb->rom_bank = 1;
            }
            else if (addr < 0x6000) {
                gb->ram_bank = val;
            }
            else {
                // 0x00 -> 0x01 전이 시 현재 RTC 값을 래치
                if (gb->rtc_latch_state == 0x00 && val == 0x01) {
                    update_rtc(gb);
                    memcpy(gb->rtc_latched, gb->rtc_regs, sizeof(gb->rtc_regs));
                }
                gb->rtc_latch_state = val;
            }
            break;

        case MBC_5:
            if (addr < 0x2000) {
                gb->ram_enable = ((val & 0x0F) == 0x0A);
            }
            else if (addr < 0x3000) {
                gb->rom_bank = (gb->rom_bank & 0x100) | val;
            }
            else if (addr < 0x4000) {
                gb->rom_bank = (gb->rom_bank & 0x0FF) | ((val & 0x01) << 8);
            }
            else if (addr < 0x6000) {
                gb->ram_bank = val & 0x0F;
            }
            break;

        default:
            break;
        }
        return;
    }

    // 3) VRAM & WRAM 뱅크 쓰기
    if (addr >= 0x8000 && addr < 0xA000) {
        gb->vram[gb->vram_bank][addr - 0x8000] = val;
        return;
    }
    if (addr >= 0xC000 && addr < 0xD000) {
        gb->wram[0][addr - 0xC000] = val;
        return;
    }
    if (addr >= 0xD000 && addr < 0xE000) {
        gb->wram[gb->wram_bank][addr - 0xD000] = val;
        return;
    }

    // Echo RAM (기존 코드 대체)
    if (addr >= 0xE000 && addr <= 0xFDFF) {
        gb_write(gb, addr - 0x2000, val);
        return;
    }

    // 2) External RAM / RTC 쓰기 (0xA000 ~ 0xBFFF)
    if (addr >= 0xA000 && addr < 0xC000) {
        if (!gb->ram_enable) return;

        if (gb->mbc_mode == MBC_2) {
            gb->eram[addr & 0x01FF] = val & 0x0F;
            return;
        }
        if (gb->mbc_mode == MBC_3 && gb->ram_bank >= 0x08 && gb->ram_bank <= 0x0C) {
            update_rtc(gb);
            gb->rtc_regs[gb->ram_bank - 0x08] = val;
            return;
        }
        if (!gb->eram || gb->eram_size == 0) return;

        size_t bank = 0;
        if (gb->mbc_mode == MBC_1) {
            bank = (gb->mbc1_banking_mode == 1) ? (size_t)gb->mbc1_rom_bank_high : 0;
        }
        else if (gb->mbc_mode == MBC_3) {
            bank = (size_t)(gb->ram_bank & 0x03);
        }
        else if (gb->mbc_mode == MBC_5) {
            bank = (size_t)(gb->ram_bank & 0x0F);
        }
        size_t offset = (bank * 0x2000 + (addr - 0xA000)) % gb->eram_size;
        gb->eram[offset] = val;
        return;
    }

   
    if (addr == 0xFF00) { gb->joypad_select = val & 0x30; return; }
    //if (addr == 0xFF04) { gb->mem[0xFF04] = 0; return; }
    if (addr == 0xFF04) {
        gb->mem[0xFF04] = 0;
        gb->div_cycles = 0; // 내부 분주 카운터 함께 초기화
        return;
    }
    if (addr == 0xFF07) { gb->mem[0xFF07] = val & 0x07; return; }
    if (addr == 0xFF0F) { gb->mem[0xFF0F] = val | 0xE0; return; }

    if (addr == 0xFF41) {
        uint8_t cur_stat = gb->mem[0xFF41] & 0x07;
        gb->mem[0xFF41] = (val & 0xF8) | cur_stat | 0x80;
        return;
    }

    if (addr >= 0xFF10 && addr <= 0xFF26) {
        gb_write_apu(gb, addr, val);
        return;
    }

    if (addr == 0xFF46) {
        uint16_t src = (uint16_t)val << 8;
        for (int i = 0; i < 160; i++) {
            gb->mem[0xFE00 + i] = gb_read(gb, src + i);
        }
        return;
    }

    // GBC I/O 레지스터 쓰기
    if (gb->is_gbc) {
        if (addr == 0xFF4D) { // KEY1 (속도 전환 준비)
            gb->speed_switch_req = (val & 0x01) != 0;
            return;
        }
        if (addr == 0xFF4F) { // VBK (VRAM 뱅크)
            gb->vram_bank = val & 0x01;
            return;
        }
        if (addr == 0xFF51) { gb->hdma_src = (uint16_t)((val << 8) | (gb->hdma_src & 0x00F0)); return; }
        if (addr == 0xFF52) { gb->hdma_src = (uint16_t)((gb->hdma_src & 0xFF00) | (val & 0xF0)); return; }
        if (addr == 0xFF53) { gb->hdma_dst = (uint16_t)(((val & 0x1F) << 8) | (gb->hdma_dst & 0x00F0) | 0x8000); return; }
        if (addr == 0xFF54) { gb->hdma_dst = (uint16_t)((gb->hdma_dst & 0xFF00) | (val & 0xF0)); return; }

        /*
        if (addr == 0xFF55) { // HDMA5 (전송 시작/중단)
            if (gb->hdma_active && (val & 0x80) == 0) {
                // 진행 중인 HBlank DMA 강제 중단
                gb->hdma_active = false;
                gb->mem[0xFF55] = (uint8_t)((gb->hdma_len - 1) | 0x80);
                return;
            }
            int blocks = (val & 0x7F) + 1;
            if ((val & 0x80) == 0) {
                // General Purpose DMA (즉시 전체 전송)
                for (int i = 0; i < blocks * 16; i++) {
                    uint8_t data = gb_read(gb, gb->hdma_src++);
                    gb->vram[gb->vram_bank][(gb->hdma_dst++) & 0x1FFF] = data;
                }
                gb->hdma_active = false;
                gb->mem[0xFF55] = 0xFF;
            }
            else {
                // HBlank DMA 예약
                gb->hdma_len = blocks;
                gb->hdma_active = true;
                gb->mem[0xFF55] = (uint8_t)(blocks - 1);
            }
            return;
        } */
        //
        if (addr == 0xFF55) { // HDMA5
            if (gb->hdma_active && (val & 0x80) == 0) {
                gb->hdma_active = false;
                gb->mem[0xFF55] = (uint8_t)((gb->hdma_len - 1) | 0x80);
                return;
            }
            int blocks = (val & 0x7F) + 1;
            if ((val & 0x80) == 0) {
                // GDMA (즉시 전체 전송)
                for (int i = 0; i < blocks * 16; i++) {
                    uint8_t data = gb_read(gb, gb->hdma_src++);
                    gb->vram[gb->vram_bank][(gb->hdma_dst++) & 0x1FFF] = data;
                }
                gb->hdma_active = false;
                gb->mem[0xFF55] = 0xFF;
            }
            else {
                // HBlank DMA 예약
                gb->hdma_len = blocks;
                gb->hdma_active = true;
                gb->mem[0xFF55] = (uint8_t)(blocks - 1);

                // 이미 HBlank(Mode 0)이거나 LCD OFF 상태면 즉시 1블록 전송 (SameBoy/BGB 동작)
                bool lcd_off = (gb->mem[0xFF40] & 0x80) == 0;
                uint8_t cur_mode = gb->mem[0xFF41] & 0x03;
                if (lcd_off || cur_mode == 0) {
                    gb_hdma_hblank(gb);
                }
            }
            return;
        }
        //
        if (addr == 0xFF68) { gb->bcps = val; return; }
        if (addr == 0xFF69) {
            gb->bg_cram[gb->bcps & 0x3F] = val;
            if (gb->bcps & 0x80) gb->bcps = (uint8_t)(0x80 | ((gb->bcps + 1) & 0x3F));
            return;
        }
        if (addr == 0xFF6A) { gb->ocps = val; return; }
        if (addr == 0xFF6B) {
            gb->obj_cram[gb->ocps & 0x3F] = val;
            if (gb->ocps & 0x80) gb->ocps = (uint8_t)(0x80 | ((gb->ocps + 1) & 0x3F));
            return;
        }
        if (addr == 0xFF70) { // SVBK (WRAM 뱅크 1~7)
            gb->wram_bank = val & 0x07;
            if (gb->wram_bank == 0) gb->wram_bank = 1;
            return;
        }
    }

    gb->mem[addr] = val;
}