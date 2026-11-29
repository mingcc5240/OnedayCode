
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#pragma comment(lib, "comdlg32.lib")

#define SDL_MAIN_HANDLED
#include "gb.h"
#include <SDL_opengl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gl_shader.h"


static void update_joypad(GB* gb) {
    const uint8_t* keys = SDL_GetKeyboardState(NULL);
    uint8_t state = 0xFF;

    if (keys[SDL_SCANCODE_RIGHT])  state &= ~0x10;
    if (keys[SDL_SCANCODE_LEFT])   state &= ~0x20;
    if (keys[SDL_SCANCODE_UP])     state &= ~0x40;
    if (keys[SDL_SCANCODE_DOWN])   state &= ~0x80;

    if (keys[SDL_SCANCODE_Z])      state &= ~0x01; // A
    if (keys[SDL_SCANCODE_X])      state &= ~0x02; // B
    if (keys[SDL_SCANCODE_RSHIFT]) state &= ~0x04; // Select
    if (keys[SDL_SCANCODE_RETURN]) state &= ~0x08; // Start

    gb->joypad_state = state;
}

// Windows 파일 열기 대화상자
static bool open_rom_dialog(char* out_path, size_t out_size) {
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    out_path[0] = '\0';

    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = "Game Boy ROMs (*.gb;*.gbc)\0*.gb;*.gbc\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = out_path;
    ofn.nMaxFile = (DWORD)out_size;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    ofn.lpstrTitle = "Game Boy / Color ROM 선택";

    return GetOpenFileNameA(&ofn) != 0;
}

// 기존 세이브 저장 후 새 ROM으로 완전 초기화 및 로드
static bool reload_rom(GB* gb, const char* filename) {
    SDL_AudioDeviceID saved_audio = gb->audio_dev;

    gb_free_rom(gb); // 기존 게임 .sav 자동 저장 및 메모리 해제
    if (saved_audio) SDL_ClearQueuedAudio(saved_audio);

    memset(gb, 0, sizeof(GB));
    gb->audio_dev = saved_audio;
    gb->ch1_duty = 2;
    gb->ch2_duty = 2;
    gb->ch4_lfsr = 0x7FFF;

    gb_init_cpu(gb);
    gb_init_ppu(gb);

    if (!gb_load_rom(gb, filename)) {
        return false;
    }

    for (int i = 0; i < 16; i++) gb->mem[0xFF30 + i] = 0x88;
    return true;
}

int main(int argc, char* argv[]) {
   // const char* rom_path = (argc > 1) ? argv[1] : "marioTennis.gbc";// "zelda.gb"; //"Tetris.gb";

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "SDL_Init 실패: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "C GameBoy Emulator (OpenGL + SDL2)",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        GB_WIDTH * 4, GB_HEIGHT * 4,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE
    );
    if (!window) {
        fprintf(stderr, "창 생성 실패: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_GLContext gl_ctx = SDL_GL_CreateContext(window);
    SDL_GL_SetSwapInterval(1); // VSync 60FPS 동기화

    // OpenGL 텍스처 생성 (선명한 도트 확대: GL_NEAREST)
    GLuint screen_tex = 0;
    glGenTextures(1, &screen_tex);

    GLFilterSet filters;
    gl_init_filters(&filters);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    /*
    GLuint xbr_prog = gl_create_xbr_shader();
    GLint loc_tex = xbr_prog ? p_glGetUniformLocation(xbr_prog, "u_tex") : -1;
    GLint loc_size = xbr_prog ? p_glGetUniformLocation(xbr_prog, "u_texSize") : -1;
    bool use_xbr = (xbr_prog != 0); // 기본값: xBR 켜기
    */

    glBindTexture(GL_TEXTURE_2D, screen_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GB_WIDTH, GB_HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glEnable(GL_TEXTURE_2D);

    GB gb;
    memset(&gb, 0, sizeof(GB));
    gb_init_cpu(&gb);
    gb_init_ppu(&gb);

    /*
    if (!gb_init_apu(&gb) || !gb_load_rom(&gb, rom_path)) {
        gb_shutdown_apu(&gb);
        SDL_GL_DeleteContext(gl_ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }*/

    //
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE); // 드래그 앤 드롭 활성화

    char rom_file[512] = { 0 };
    if (argc > 1) {
        snprintf(rom_file, sizeof(rom_file), "%s", argv[1]);
    }
    else {
        // 기본 파일이 없으면 파일 열기 창 표시
        FILE* test = fopen("Tetris.gb", "rb");
        if (test) {
            fclose(test);
            snprintf(rom_file, sizeof(rom_file), "Tetris.gb");
        }
        else if (!open_rom_dialog(rom_file, sizeof(rom_file))) {
            gb_shutdown_apu(&gb);
            SDL_GL_DeleteContext(gl_ctx);
            SDL_DestroyWindow(window);
            SDL_Quit();
            return 0;
        }
    }

    if (!gb_init_apu(&gb) || !gb_load_rom(&gb, rom_file)) {
        gb_shutdown_apu(&gb);
        SDL_GL_DeleteContext(gl_ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }


    //

    bool running = true;
    int fps_count = 0;
    uint32_t fps_timer = SDL_GetTicks();

    while (running) {
        uint32_t frame_start = SDL_GetTicks();

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
            //if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) running = false;
            
            if (ev.type == SDL_DROPFILE) {
                char* dropped = ev.drop.file;
                if (dropped) {
                    reload_rom(&gb, dropped);
                    SDL_free(dropped);
                }
            }
            if (ev.type == SDL_KEYDOWN) {
                if (ev.key.keysym.sym == SDLK_ESCAPE) running = false;
                //if (ev.key.keysym.sym == SDLK_F1 && xbr_prog) use_xbr = !use_xbr;
                if (ev.key.keysym.sym == SDLK_F1) {
                    filters.mode = (FilterMode)((filters.mode + 1) % FILTER_COUNT);
                }
                // F2 또는 Ctrl+O 로 새 게임 불러오기
                bool open_key = (ev.key.keysym.sym == SDLK_F2) ||
                    (ev.key.keysym.sym == SDLK_o && (ev.key.keysym.mod & KMOD_CTRL));
                if (open_key) {
                    char new_rom[512];
                    if (open_rom_dialog(new_rom, sizeof(new_rom))) {
                        reload_rom(&gb, new_rom);
                    }
                }
            }
        }

        update_joypad(&gb);

        int cycles_this_frame = 0;
        while (cycles_this_frame < CYCLES_PER_FRAME) {
            int c = gb_step_cpu(&gb);
            c += gb_handle_interrupts(&gb); // 인터럽트 20사이클 합산
            gb_update_timers(&gb, c);

            // 더블 스피드일 때는 PPU/APU에 절반 사이클만 전달
            int base_c = gb.double_speed ? (c >> 1) : c;
            

            gb_update_ppu(&gb, base_c);
            gb_update_apu(&gb, base_c);
           // gb_handle_interrupts(&gb);
            cycles_this_frame += base_c;
        }

        gb_flush_audio(&gb);

        // OpenGL 렌더링
        int win_w, win_h;
        SDL_GetWindowSize(window, &win_w, &win_h);
        glViewport(0, 0, win_w, win_h);
        glClear(GL_COLOR_BUFFER_BIT);

        glBindTexture(GL_TEXTURE_2D, screen_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GB_WIDTH, GB_HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, gb.framebuffer);

        /*
        if (use_xbr && xbr_prog) {
            p_glUseProgram(xbr_prog);
            p_glUniform1i(loc_tex, 0);
            p_glUniform2f(loc_size, (float)GB_WIDTH, (float)GB_HEIGHT);
        }
        else if (p_glUseProgram) {
            p_glUseProgram(0);
        } */

        gl_apply_filter(&filters, GB_WIDTH, GB_HEIGHT, win_w, win_h);
        glBegin(GL_QUADS);
            glTexCoord2f(0.0f, 1.0f); glVertex2f(-1.0f, -1.0f);
            glTexCoord2f(1.0f, 1.0f); glVertex2f( 1.0f, -1.0f);
            glTexCoord2f(1.0f, 0.0f); glVertex2f( 1.0f,  1.0f);
            glTexCoord2f(0.0f, 0.0f); glVertex2f(-1.0f,  1.0f);
        glEnd();

        SDL_GL_SwapWindow(window);

        // FPS 타이틀 갱신
        fps_count++;
        uint32_t now = SDL_GetTicks();
        /*
        if (now - fps_timer >= 1000) {
            char title[128];
            //snprintf(title, sizeof(title), "C GameBoy (OpenGL + SDL2) - FPS: %d", fps_count);
            snprintf(title, sizeof(title),
                "GBC - FPS: %d | VB: %d | DS:%d",
                fps_count, gb.vblank_count, gb.double_speed);

            SDL_SetWindowTitle(window, title);
            fps_count = 0;
            fps_timer = now;
        } */
        if (now - fps_timer >= 1000) {
            int max_cpu_cycles = gb.double_speed ? (CYCLES_PER_FRAME * 2 * 60) : (CYCLES_PER_FRAME * 60);
            int halt_pct = (int)((int64_t)gb.halt_cycles * 100 / max_cpu_cycles);
            char title[128];
            snprintf(title, sizeof(title),
                "GBC - FPS:%d | VB:%d | %s",
                fps_count, gb.vblank_count, FILTER_NAMES[filters.mode]);

            SDL_SetWindowTitle(window, title);
            fps_count = 0;
            gb.vblank_count = 0;
            gb.stat_irq_count = 0;
            gb.halt_cycles = 0;
            fps_timer = now;
        }

        // VSync 미작동 환경 대비 60FPS 프레임 제한
        uint32_t frame_time = SDL_GetTicks() - frame_start;
       // if (frame_time < 16) SDL_Delay(16 - frame_time);
    }

    gb_shutdown_apu(&gb);
    gb_free_rom(&gb);
    glDeleteTextures(1, &screen_tex);
    //if (xbr_prog && p_glDeleteProgram) p_glDeleteProgram(xbr_prog);
    gl_destroy_filters(&filters);
    SDL_GL_DeleteContext(gl_ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}