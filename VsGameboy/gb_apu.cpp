#include "gb.h"
#include <stdio.h>
#include <string.h>

static const uint8_t DUTY_TABLE[4][8] = {
    {0, 0, 0, 0, 0, 0, 0, 1},
    {1, 0, 0, 0, 0, 0, 0, 1},
    {1, 0, 0, 0, 0, 1, 1, 1},
    {0, 1, 1, 1, 1, 1, 1, 0}
};

static int get_noise_period(GB* gb) {
    int base_div = gb->ch4_div_code << 4;
    if (base_div == 0) base_div = 8;
    return base_div << gb->ch4_clock_shift;
}

bool gb_init_apu(GB* gb) {
    SDL_AudioSpec want = {0}, have = {0};
    want.freq = APU_SAMPLE_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;

    gb->audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (gb->audio_dev == 0) {
        fprintf(stderr, "SDL_OpenAudioDevice 실패: %s\n", SDL_GetError());
        return false;
    }

    gb->ch1_duty = 2;
    gb->ch2_duty = 2;
    gb->ch4_lfsr = 0x7FFF;
    for (int i = 0; i < 16; i++) gb->mem[0xFF30 + i] = 0x88;

    SDL_PauseAudioDevice(gb->audio_dev, 0);
    return true;
}

void gb_shutdown_apu(GB* gb) {
    if (gb->audio_dev != 0) {
        SDL_CloseAudioDevice(gb->audio_dev);
        gb->audio_dev = 0;
    }
}

void gb_write_apu(GB* gb, uint16_t addr, uint8_t val) {
    gb->mem[addr] = val;

    switch (addr) {
        case 0xFF10:
            gb->ch1_sweep_period = (val >> 4) & 7;
            gb->ch1_sweep_dir    = (val >> 3) & 1;
            gb->ch1_sweep_shift  = val & 7;
            break;
        case 0xFF11:
            gb->ch1_duty = (val >> 6) & 3;
            gb->ch1_len  = 64 - (val & 0x3F);
            break;
        case 0xFF12:
            gb->ch1_init_vol   = (val >> 4) & 0x0F;
            gb->ch1_env_dir    = (val >> 3) & 1;
            gb->ch1_env_period = val & 7;
            if ((val & 0xF8) == 0) gb->ch1_enabled = 0;
            break;
        case 0xFF13:
            gb->ch1_freq = (gb->ch1_freq & 0x700) | val;
            break;
        case 0xFF14:
            gb->ch1_freq = (gb->ch1_freq & 0xFF) | ((val & 7) << 8);
            gb->ch1_len_enable = (val >> 6) & 1;
            if (val & 0x80) {
                gb->ch1_enabled = 1;
                if (gb->ch1_len == 0) gb->ch1_len = 64;
                gb->ch1_timer = (2048 - gb->ch1_freq) * 4;
                gb->ch1_vol = gb->ch1_init_vol;
                gb->ch1_env_timer = gb->ch1_env_period;
                gb->ch1_sweep_freq = gb->ch1_freq;
                gb->ch1_sweep_timer = gb->ch1_sweep_period ? gb->ch1_sweep_period : 8;
                gb->ch1_sweep_enabled = (gb->ch1_sweep_period > 0) || (gb->ch1_sweep_shift > 0);
            }
            break;

        case 0xFF16:
            gb->ch2_duty = (val >> 6) & 3;
            gb->ch2_len  = 64 - (val & 0x3F);
            break;
        case 0xFF17:
            gb->ch2_init_vol   = (val >> 4) & 0x0F;
            gb->ch2_env_dir    = (val >> 3) & 1;
            gb->ch2_env_period = val & 7;
            if ((val & 0xF8) == 0) gb->ch2_enabled = 0;
            break;
        case 0xFF18:
            gb->ch2_freq = (gb->ch2_freq & 0x700) | val;
            break;
        case 0xFF19:
            gb->ch2_freq = (gb->ch2_freq & 0xFF) | ((val & 7) << 8);
            gb->ch2_len_enable = (val >> 6) & 1;
            if (val & 0x80) {
                gb->ch2_enabled = 1;
                if (gb->ch2_len == 0) gb->ch2_len = 64;
                gb->ch2_timer = (2048 - gb->ch2_freq) * 4;
                gb->ch2_vol = gb->ch2_init_vol;
                gb->ch2_env_timer = gb->ch2_env_period;
            }
            break;

        case 0xFF1A:
            gb->ch3_dac = (val >> 7) & 1;
            if (!gb->ch3_dac) gb->ch3_enabled = 0;
            break;
        case 0xFF1B: gb->ch3_len = 256 - val; break;
        case 0xFF1C: gb->ch3_vol_shift = (val >> 5) & 3; break;
        case 0xFF1D: gb->ch3_freq = (gb->ch3_freq & 0x700) | val; break;
        case 0xFF1E:
            gb->ch3_freq = (gb->ch3_freq & 0xFF) | ((val & 7) << 8);
            gb->ch3_len_enable = (val >> 6) & 1;
            if ((val & 0x80) && gb->ch3_dac) {
                gb->ch3_enabled = 1;
                if (gb->ch3_len == 0) gb->ch3_len = 256;
                gb->ch3_timer = (2048 - gb->ch3_freq) * 2;
                gb->ch3_pos = 0;
            }
            break;

        case 0xFF20: gb->ch4_len = 64 - (val & 0x3F); break;
        case 0xFF21:
            gb->ch4_init_vol   = (val >> 4) & 0x0F;
            gb->ch4_env_dir    = (val >> 3) & 1;
            gb->ch4_env_period = val & 7;
            if ((val & 0xF8) == 0) gb->ch4_enabled = 0;
            break;
        case 0xFF22:
            gb->ch4_clock_shift = (val >> 4) & 0x0F;
            gb->ch4_width_mode  = (val >> 3) & 1;
            gb->ch4_div_code    = val & 7;
            break;
        case 0xFF23:
            gb->ch4_len_enable = (val >> 6) & 1;
            if (val & 0x80) {
                gb->ch4_enabled = 1;
                if (gb->ch4_len == 0) gb->ch4_len = 64;
                gb->ch4_vol = gb->ch4_init_vol;
                gb->ch4_env_timer = gb->ch4_env_period;
                gb->ch4_lfsr = 0x7FFF;
                gb->ch4_timer = get_noise_period(gb);
            }
            break;

        case 0xFF26:
            if ((val & 0x80) == 0) {
                gb->ch1_enabled = gb->ch2_enabled = gb->ch3_enabled = gb->ch4_enabled = 0;
            }
            break;
    }
}

static void step_frame_sequencer(GB* gb) {
    if ((gb->apu_frame_seq_step & 1) == 0) {
        if (gb->ch1_len_enable && gb->ch1_len > 0 && --gb->ch1_len == 0) gb->ch1_enabled = 0;
        if (gb->ch2_len_enable && gb->ch2_len > 0 && --gb->ch2_len == 0) gb->ch2_enabled = 0;
        if (gb->ch3_len_enable && gb->ch3_len > 0 && --gb->ch3_len == 0) gb->ch3_enabled = 0;
        if (gb->ch4_len_enable && gb->ch4_len > 0 && --gb->ch4_len == 0) gb->ch4_enabled = 0;
    }

    if (gb->apu_frame_seq_step == 2 || gb->apu_frame_seq_step == 6) {
        if (gb->ch1_sweep_enabled && gb->ch1_sweep_period > 0) {
            if (--gb->ch1_sweep_timer <= 0) {
                gb->ch1_sweep_timer = gb->ch1_sweep_period;
                int delta = gb->ch1_sweep_freq >> gb->ch1_sweep_shift;
                int new_freq = gb->ch1_sweep_dir ? (gb->ch1_sweep_freq - delta) : (gb->ch1_sweep_freq + delta);
                if (new_freq > 2047) {
                    gb->ch1_enabled = 0;
                } else if (gb->ch1_sweep_shift > 0 && new_freq >= 0) {
                    gb->ch1_sweep_freq = new_freq;
                    gb->ch1_freq = new_freq;
                }
            }
        }
    }

    if (gb->apu_frame_seq_step == 7) {
        if (gb->ch1_env_period > 0 && --gb->ch1_env_timer <= 0) {
            gb->ch1_env_timer = gb->ch1_env_period;
            if (gb->ch1_env_dir && gb->ch1_vol < 15) gb->ch1_vol++;
            else if (!gb->ch1_env_dir && gb->ch1_vol > 0) gb->ch1_vol--;
        }
        if (gb->ch2_env_period > 0 && --gb->ch2_env_timer <= 0) {
            gb->ch2_env_timer = gb->ch2_env_period;
            if (gb->ch2_env_dir && gb->ch2_vol < 15) gb->ch2_vol++;
            else if (!gb->ch2_env_dir && gb->ch2_vol > 0) gb->ch2_vol--;
        }
        if (gb->ch4_env_period > 0 && --gb->ch4_env_timer <= 0) {
            gb->ch4_env_timer = gb->ch4_env_period;
            if (gb->ch4_env_dir && gb->ch4_vol < 15) gb->ch4_vol++;
            else if (!gb->ch4_env_dir && gb->ch4_vol > 0) gb->ch4_vol--;
        }
    }

    gb->apu_frame_seq_step = (gb->apu_frame_seq_step + 1) & 7;
}

static void mix_and_write_sample(GB* gb) {
    if (gb->sample_write_idx >= APU_SAMPLES_PER_FRAME) return;

    int s1 = 0, s2 = 0, s3 = 0, s4 = 0;
    if (gb->ch1_enabled) s1 = DUTY_TABLE[gb->ch1_duty][gb->ch1_duty_pos] ? gb->ch1_vol : -gb->ch1_vol;
    if (gb->ch2_enabled) s2 = DUTY_TABLE[gb->ch2_duty][gb->ch2_duty_pos] ? gb->ch2_vol : -gb->ch2_vol;
    if (gb->ch3_enabled && gb->ch3_vol_shift > 0) {
        uint8_t wb = gb->mem[0xFF30 + (gb->ch3_pos >> 1)];
        int nib = (gb->ch3_pos & 1) ? (wb & 0x0F) : ((wb >> 4) & 0x0F);
        s3 = (nib >> (gb->ch3_vol_shift - 1)) - 8;
    }
    if (gb->ch4_enabled) s4 = ((gb->ch4_lfsr & 1) == 0) ? gb->ch4_vol : -gb->ch4_vol;

    uint8_t nr50 = gb->mem[0xFF24];
    uint8_t nr51 = gb->mem[0xFF25];
    int left_mix = 0, right_mix = 0;

    if (nr51 & 0x10) left_mix += s1;
    if (nr51 & 0x20) left_mix += s2;
    if (nr51 & 0x40) left_mix += s3;
    if (nr51 & 0x80) left_mix += s4;

    if (nr51 & 0x01) right_mix += s1;
    if (nr51 & 0x02) right_mix += s2;
    if (nr51 & 0x04) right_mix += s3;
    if (nr51 & 0x08) right_mix += s4;

    int left_vol  = ((nr50 >> 4) & 7) + 1;
    int right_vol = (nr50 & 7) + 1;

    int pcm_l = left_mix * left_vol * 64;
    int pcm_r = right_mix * right_vol * 64;
    if (pcm_l > 32767) pcm_l = 32767; else if (pcm_l < -32768) pcm_l = -32768;
    if (pcm_r > 32767) pcm_r = 32767; else if (pcm_r < -32768) pcm_r = -32768;

    gb->audio_buf[gb->sample_write_idx * 2]     = (int16_t)pcm_l;
    gb->audio_buf[gb->sample_write_idx * 2 + 1] = (int16_t)pcm_r;
    gb->sample_write_idx++;
}

void gb_update_apu(GB* gb, int cycles) {
    if ((gb->mem[0xFF26] & 0x80) == 0) return;

    gb->apu_frame_seq_clock += cycles;
    if (gb->apu_frame_seq_clock >= 8192) {
        gb->apu_frame_seq_clock -= 8192;
        step_frame_sequencer(gb);
    }

    if (gb->ch1_enabled) {
        gb->ch1_timer -= cycles;
        while (gb->ch1_timer <= 0) {
            gb->ch1_timer += (2048 - gb->ch1_freq) * 4;
            gb->ch1_duty_pos = (gb->ch1_duty_pos + 1) & 7;
        }
    }
    if (gb->ch2_enabled) {
        gb->ch2_timer -= cycles;
        while (gb->ch2_timer <= 0) {
            gb->ch2_timer += (2048 - gb->ch2_freq) * 4;
            gb->ch2_duty_pos = (gb->ch2_duty_pos + 1) & 7;
        }
    }
    if (gb->ch3_enabled) {
        gb->ch3_timer -= cycles;
        while (gb->ch3_timer <= 0) {
            gb->ch3_timer += (2048 - gb->ch3_freq) * 2;
            gb->ch3_pos = (gb->ch3_pos + 1) & 31;
        }
    }
    if (gb->ch4_enabled) {
        gb->ch4_timer -= cycles;
        while (gb->ch4_timer <= 0) {
            gb->ch4_timer += get_noise_period(gb);
            int xor_bit = (gb->ch4_lfsr & 1) ^ ((gb->ch4_lfsr >> 1) & 1);
            gb->ch4_lfsr = (gb->ch4_lfsr >> 1) | (xor_bit << 14);
            if (gb->ch4_width_mode) {
                gb->ch4_lfsr = (gb->ch4_lfsr & ~0x40) | (xor_bit << 6);
            }
        }
    }

    gb->apu_sample_clock += cycles;
    while (gb->apu_sample_clock >= APU_CYCLES_PER_SAMPLE) {
        gb->apu_sample_clock -= APU_CYCLES_PER_SAMPLE;
        mix_and_write_sample(gb);
    }
}

void gb_flush_audio(GB* gb) {
    while (gb->sample_write_idx < APU_SAMPLES_PER_FRAME) {
        mix_and_write_sample(gb);
    }
    // 오디오 큐가 과도하게 쌓여 지연이 생기는 것을 방지 (최대 ~4프레임 분량 유지)
    if (SDL_GetQueuedAudioSize(gb->audio_dev) < sizeof(gb->audio_buf) * 4) {
        SDL_QueueAudio(gb->audio_dev, gb->audio_buf, sizeof(gb->audio_buf));
    }
    gb->sample_write_idx = 0;
}