#ifndef GB_H
#define GB_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <SDL.h>

#define GB_WIDTH  160
#define GB_HEIGHT 144
#define CYCLES_PER_FRAME 70224

#define FLAG_Z 0x80
#define FLAG_N 0x40
#define FLAG_H 0x20
#define FLAG_C 0x10

#define APU_SAMPLE_RATE 44100
#define APU_SAMPLES_PER_FRAME 735
#define APU_CYCLES_PER_SAMPLE (4194304.0 / 44100.0)

typedef enum {
    MBC_NONE = 0,
    MBC_1,
    MBC_2,
    MBC_3,
    MBC_5
} MBCMode;

typedef struct {
    // CPU 레지스터
    uint8_t a, f, b, c, d, e, h, l;
    uint16_t sp, pc;
    bool ime;
    bool ime_scheduled; // EI 지연 활성화 플래그
    bool halted;

    int halt_cycles;
    int stat_irq_count;

    // MMU (추후 MBC 및 GBC 뱅크 확장을 위한 필드 포함)
    uint8_t mem[65536];
    uint8_t* rom;
    size_t rom_size;
    uint8_t* eram;
    size_t eram_size;

    uint8_t mbc_type;
    MBCMode mbc_mode;
    bool has_battery;
    bool has_rtc;
    char sav_path[512];

    bool ram_enable;
    int rom_bank;
    int ram_bank;
    int mbc1_banking_mode;
    int mbc1_rom_bank_low;
    int mbc1_rom_bank_high;

    // MBC3 RTC (Real Time Clock)
    uint8_t rtc_regs[5];    // 0:S, 1:M, 2:H, 3:DL, 4:DH
    uint8_t rtc_latched[5];
    uint8_t rtc_latch_state;
    int64_t rtc_last_time;

    uint8_t joypad_state;
    uint8_t joypad_select;

    // 타이머
    int div_cycles;
    int tima_cycles;
    int vblank_count;

    // PPU
    int ppu_cycles;
    int stat_irq_line;
    uint32_t framebuffer[GB_WIDTH * GB_HEIGHT]; // ABGR8888 (OpenGL GL_RGBA)
    uint32_t dmg_palette[4];
    uint8_t bg_color_index[GB_WIDTH];

    // APU (SDL2)
    SDL_AudioDeviceID audio_dev;
    int16_t audio_buf[APU_SAMPLES_PER_FRAME * 2]; // 스테레오 (L, R)
    int sample_write_idx;
    double apu_sample_clock;
    int apu_frame_seq_clock;
    int apu_frame_seq_step;

    // CH1
    int ch1_enabled, ch1_duty, ch1_duty_pos, ch1_timer, ch1_freq;
    int ch1_len, ch1_len_enable, ch1_vol, ch1_init_vol, ch1_env_dir, ch1_env_period, ch1_env_timer;
    int ch1_sweep_period, ch1_sweep_dir, ch1_sweep_shift, ch1_sweep_timer, ch1_sweep_freq, ch1_sweep_enabled;

    // CH2
    int ch2_enabled, ch2_duty, ch2_duty_pos, ch2_timer, ch2_freq;
    int ch2_len, ch2_len_enable, ch2_vol, ch2_init_vol, ch2_env_dir, ch2_env_period, ch2_env_timer;

    // CH3
    int ch3_enabled, ch3_dac, ch3_pos, ch3_timer, ch3_freq;
    int ch3_len, ch3_len_enable, ch3_vol_shift;

    // CH4
    int ch4_enabled, ch4_lfsr, ch4_timer, ch4_div_code, ch4_width_mode, ch4_clock_shift;
    int ch4_len, ch4_len_enable, ch4_vol, ch4_init_vol, ch4_env_dir, ch4_env_period, ch4_env_timer;

    // --- GBC 전용 필드 (GB 구조체 하단에 추가) ---
    bool is_gbc;

    // VRAM (2뱅크 x 8KB) & WRAM (8뱅크 x 4KB)
    uint8_t vram[2][0x2000];
    int vram_bank;
    uint8_t wram[8][0x1000];
    int wram_bank;

    // 컬러 팔레트 RAM (BG 8팔레트x4색, OBJ 8팔레트x4색 = 각 64바이트)
    uint8_t bg_cram[64];
    uint8_t obj_cram[64];
    uint8_t bcps;
    uint8_t ocps;

    // HDMA (GDMA / HBlank DMA)
    uint16_t hdma_src;
    uint16_t hdma_dst;
    int hdma_len;       // 남은 16바이트 블록 수
    bool hdma_active;

    // 더블 스피드 모드 (KEY1: 0xFF4D)
    bool double_speed;
    bool speed_switch_req;

    // PPU용 BG 우선순위 버퍼 (GBC 타일 속성 Bit 7)
    uint8_t bg_priority[GB_WIDTH];
} GB;

// MMU
bool gb_load_rom(GB* gb, const char* filename);
void gb_free_rom(GB* gb);
uint8_t gb_read(GB* gb, uint16_t addr);
void gb_write(GB* gb, uint16_t addr, uint8_t val);
void gb_save_ram(GB* gb);
void gb_hdma_hblank(GB* gb);

// CPU
void gb_init_cpu(GB* gb);
int gb_step_cpu(GB* gb);
int gb_handle_interrupts(GB* gb);
void gb_update_timers(GB* gb, int cycles);

// PPU
void gb_init_ppu(GB* gb);
void gb_update_ppu(GB* gb, int cycles);

// APU
bool gb_init_apu(GB* gb);
void gb_shutdown_apu(GB* gb);
void gb_write_apu(GB* gb, uint16_t addr, uint8_t val);
void gb_update_apu(GB* gb, int cycles);
void gb_flush_audio(GB* gb);

#endif