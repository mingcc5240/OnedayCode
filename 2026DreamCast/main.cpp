#include <windows.h>
#include "Memory.h"
#include "SH4.h"
#include "Renderer.h"

// main.cpp 상단에 추가
#include <string>


LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (uMsg == WM_ERASEBKGND) return 1; // 윈도우 배경 지우기 깜빡임 방지
    if (uMsg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
const wchar_t CLASS_NAME[] = L"DreamcastEmuWindow";
WNDCLASS wc = {};
wc.lpfnWndProc = WindowProc;
wc.hInstance = hInstance;
wc.lpszClassName = CLASS_NAME;
RegisterClass(&wc);
RECT wr = { 0, 0, Renderer::WIDTH, Renderer::HEIGHT };
AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
HWND hwnd = CreateWindowEx(
0, CLASS_NAME, L"Dreamcast Emulator - BIOS Boot Engine",
WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
wr.right - wr.left, wr.bottom - wr.top,
nullptr, nullptr, hInstance, nullptr
);
if (!hwnd) return 0;
ShowWindow(hwnd, nCmdShow);
Renderer renderer;
if (!renderer.Initialize(hwnd)) {
MessageBox(hwnd, L"DirectX 11 초기화 실패!", L"Error", MB_ICONERROR);
return 0;
}
Memory memory;
if (!memory.LoadBIOS("dc_boot.bin")) {
MessageBox(hwnd, L"dc_boot.bin 파일을 찾을 수 없거나 크기가 2MB가 아닙니다.", L"BIOS Error", MB_ICONWARNING);
}

if (memory.gdrom.LoadCUE("SoulCalibur.cue")) {
    memory.hw.gd_secnum = 0x82;
}
else {
    MessageBoxA(hwnd, "CUE 파일 로드 실패! 경로와 파일명을 확인하세요.", "GD-ROM", MB_ICONWARNING);
}

SH4 cpu(memory);
MSG msg = {};
while (msg.message != WM_QUIT) {
    if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    } else {

 

 //
 if (!cpu.halted) {
     memory.ta.renderTriggered = false;
     for (int i = 0; i < 2000000; ++i) {
         cpu.Step();
         if (cpu.halted || memory.ta.renderTriggered) break;
     }
 }
 memory.TriggerVBlank();
 // STARTRENDER가 발생했거나 아직 3D 배치가 없을 때만 화면 갱신
 //if (memory.ta.renderTriggered || memory.ta.renderBatches.empty()) {
     renderer.RenderFrame(memory);
 //}
 //
if (GetAsyncKeyState(VK_F1) & 1) {
    uint32_t pc = cpu.GetPC();
    
    std::string dump;
    for (uint32_t a = pc - 8; a <= pc + 12; a += 2) {
        uint16_t op = memory.Read16(a);
        dump += std::format("{}{:#010x}: {:04X} ({})\n",
            (a == pc ? ">> " : "   "), a, op, SH4Disasm::Disassemble(a, op));
    }
    /*

    std::string info = std::format(
        "PC: {:#010x} | SR: {:#010x}\nR0: {:#010x} | R1: {:#010x} | PR: {:#010x}\nLastHWRead: {:#010x}\nLastHWWrite: {:#010x}\nISTNRM: {:#010x} | IML6: {:#010x} | IML4: {:#010x}\n\n{}",
        pc, cpu.GetSR(), cpu.GetR(0), cpu.GetR(1), cpu.GetPR(),
        memory.lastHWRead, memory.lastHWWrite,
        memory.hw.sb_istnrm, memory.hw.sb_iml6nrm, memory.hw.sb_iml4nrm, dump
    );
    */
    //
    std::string postLog;
    for (int i = 0; i < memory.hw.gd_postReadCount; ++i) {
        postLog += std::format("{:02X} ", memory.hw.gd_postReadCmds[i]);
    }
   
   
    std::string gdLog;
    int start = (memory.hw.gd_cmdCount > 16) ? (memory.hw.gd_cmdCount - 16) : 0;
    for (int i = start; i < memory.hw.gd_cmdCount; ++i) {
        gdLog += std::format("{:02X} ", memory.hw.gd_lastCmds[i & 15]);
    }

    std::string info = std::format(
        "PC: {:#010x} | SR: {:#010x}\nR0: {:#010x} | R1: {:#010x} | PR: {:#010x}\n"
        "GD Loaded: {} | SecNum: {:#04x} | CmdCnt: {} | ReadCalls: {}\n"
        "Last GD Cmds: {}\n\n{}"
        "GD Loaded: {} | DMA: {} | ReadCalls: {} | IP: [{}]\n"
        "LastFAD: {} (Cnt: {}) | PostRead: {}\n\n{}",
        pc, cpu.GetSR(), cpu.GetR(0), cpu.GetR(1), cpu.GetPR(),
        memory.gdrom.discLoaded ? 1 : 0, memory.hw.gd_secnum,
        memory.hw.gd_cmdCount, memory.hw.gd_readCalls, gdLog, dump,
        memory.gdrom.discLoaded ? 1 : 0, memory.hw.gd_dmaCalls,
        memory.hw.gd_readCalls, memory.hw.gd_ipHeader,
        memory.hw.gd_lastFad, memory.hw.gd_lastCnt, postLog, dump
    );

    //
    MessageBoxA(hwnd, info.c_str(), "Loop Diagnosis (F1)", MB_OK);
}

// while 루프 내부 renderer.RenderFrame(memory); 바로 아래에 추가
/*
static int frameCount = 0;
if (++frameCount % 30 == 0) {
    wchar_t title[128];
    swprintf_s(title, L"DC Emu | HALT: %d | TA Batches: %zu | ISP_BG: 0x%08X",
        cpu.halted ? 1 : 0,
        memory.ta.batches.size(),
        memory.hw.isp_backgnd_t);
    SetWindowTextW(hwnd, title);
}*/
static int frameCount = 0;
if (++frameCount % 10 == 0) {
    wchar_t title[160];
    swprintf_s(title, L"DC Emu | TA: %zu | MDMA: %u | BTN: 0x%04X | PC: 0x%08X",
        memory.ta.renderBatches.size(),
        memory.maple.dmaCount,
        memory.maple.GetButtonState(),
        cpu.GetPC());
    SetWindowTextW(hwnd, title);
}


}
}
return 0;
}