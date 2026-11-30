#pragma once
#include <cstdint>
#include <vector>
#include <cstring>
#include <windows.h>

class MapleBus {
public:
    uint32_t mdstar = 0;
    uint32_t mden = 0;

    uint32_t dmaCount = 0; // BIOS가 Maple DMA를 호출한 누적 횟수

    // 현재 키보드 상태를 읽어 드림캐스트 16비트 버튼 마스크 생성 (0 = 눌림, 1 = 떼짐)
    uint16_t GetButtonState() const {
        uint16_t buttons = 0xFFFF; // 기본값: 모든 버튼 떼짐

        auto isDown = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };

        if (isDown('X') || isDown(VK_BACK))   buttons &= ~(1 << 1);  // B 버튼
        if (isDown('Z') || isDown(VK_RETURN)) buttons &= ~(1 << 2);  // A 버튼 (결정)
        if (isDown(VK_SPACE))                 buttons &= ~(1 << 3);  // Start 버튼
        if (isDown(VK_UP))                    buttons &= ~(1 << 4);  // D-Pad Up
        if (isDown(VK_DOWN))                  buttons &= ~(1 << 5);  // D-Pad Down
        if (isDown(VK_LEFT))                  buttons &= ~(1 << 6);  // D-Pad Left
        if (isDown(VK_RIGHT))                 buttons &= ~(1 << 7);  // D-Pad Right
        if (isDown('S'))                      buttons &= ~(1 << 9);  // Y 버튼
        if (isDown('A'))                      buttons &= ~(1 << 10); // X 버튼

        return buttons;
    }

    void ExecuteDMA(std::vector<uint8_t>& ram, uint32_t ramMask) {
        if ((mden & 1) == 0) return;

        dmaCount++;

        uint32_t addr = mdstar & ramMask;

        for (int packet = 0; packet < 16; ++packet) {
            if (addr + 12 > ram.size()) break;

            uint32_t header   = *reinterpret_cast<uint32_t*>(&ram[addr]);
            uint32_t recvAddr = *reinterpret_cast<uint32_t*>(&ram[addr + 4]) & ramMask;
            uint32_t cmdWord  = *reinterpret_cast<uint32_t*>(&ram[addr + 8]);

            bool lastDescriptor = (header & 0x80000000) != 0;
            uint8_t length      = header & 0xFF;        // 전송 데이터 워드 수
            uint8_t port        = (header >> 16) & 0x3; // 0: Port A, 1: Port B...
            uint8_t pattern     = (header >> 8) & 0x7;

            uint8_t command  = cmdWord & 0xFF;          // Maple 명령어 코드
            uint8_t destAddr = (cmdWord >> 8) & 0xFF;   // 수신 대상 (0x20 = 메인 컨트롤러)
            uint8_t srcAddr  = (cmdWord >> 16) & 0xFF;  // 발신 대상 (0x00 = 드림캐스트 본체)

            // Port A (port == 0)의 메인 컨트롤러(destAddr == 0x20)만 연결된 것으로 응답
            if (pattern == 0) {
                if (port == 0 && destAddr == 0x20) {
                    HandleControllerCommand(ram, recvAddr, command, srcAddr, destAddr);
                } else {
                    // 다른 포트나 서브 장치(VMU 슬롯 등)는 연결 안 됨(0xFFFFFFFF) 응답
                    if (recvAddr + 4 <= ram.size()) {
                        *reinterpret_cast<uint32_t*>(&ram[recvAddr]) = 0xFFFFFFFF;
                    }
                }
            }

            if (lastDescriptor) break;
            addr += (length + 3) * 4;
        }
    }

private:
    void WriteWord(std::vector<uint8_t>& ram, uint32_t addr, uint32_t val) {
        if (addr + 4 <= ram.size()) {
            *reinterpret_cast<uint32_t*>(&ram[addr]) = val;
        }
    }

    void HandleControllerCommand(std::vector<uint8_t>& ram, uint32_t recvAddr, uint8_t cmd, uint8_t hostAddr, uint8_t padAddr) {
        switch (cmd) {
        case 0x01: { // Device Request -> 응답 코드 0x05 (Device Status, 28워드)
            // Dest = hostAddr (bits 8~15), Src = padAddr (bits 16~23)
            uint32_t respHeader = (28 << 24) | (padAddr << 16) | (hostAddr << 8) | 0x05;
            WriteWord(ram, recvAddr + 0, respHeader);
            WriteWord(ram, recvAddr + 4, 0x01000000);  // Function: Controller (Big-Endian 0x00000001)
            WriteWord(ram, recvAddr + 8, 0xFE060F00);  // Function Data (Big-Endian 0x000F06FE)
            WriteWord(ram, recvAddr + 12, 0x00000000);
            WriteWord(ram, recvAddr + 16, 0x00000000);
            WriteWord(ram, recvAddr + 20, 0x00FF0000); // Region: All, Direction: Up

            const char* name = "Dreamcast Controller          ";
            if (recvAddr + 54 <= ram.size()) {
                std::memcpy(&ram[recvAddr + 24], name, 30);
            }
            const char* license = "Produced By or Under License From SEGA ENTERPRISES,LTD.     ";
            if (recvAddr + 114 <= ram.size()) {
                std::memcpy(&ram[recvAddr + 54], license, 60);
            }
            WriteWord(ram, recvAddr + 112, 0x01AE01F4);
            break;
        }

        case 0x09: { // Get Condition -> 응답 코드 0x08 (Data Transfer, 3워드)
            uint32_t respHeader = (3 << 24) | (padAddr << 16) | (hostAddr << 8) | 0x08;
            WriteWord(ram, recvAddr + 0, respHeader);
            WriteWord(ram, recvAddr + 4, 0x01000000); // Function: Controller (Big-Endian)

            uint16_t buttons = GetButtonState();
            uint32_t word2 = (0x00 << 24) | (0x00 << 16) | buttons;
            WriteWord(ram, recvAddr + 8, word2);
            WriteWord(ram, recvAddr + 12, 0x80808080); // 아날로그 스틱 중립
            break;
        }

        default:
            WriteWord(ram, recvAddr, (0 << 24) | (padAddr << 16) | (hostAddr << 8) | 0x07);
            break;
        }
    }

};