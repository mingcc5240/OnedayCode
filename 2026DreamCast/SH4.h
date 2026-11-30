#pragma once
#include "Memory.h"
#include "SH4_Disasm.h"
#include <cstdint>
#include <array>
#include <format>
#include <cmath>
#include <cstring>
#include <windows.h>

class SH4 {
public:
    uint32_t GetPC() const { return PC; }
    uint32_t GetSR() const { return SR; }
    uint32_t GetPR() const { return PR; }
    uint32_t GetR(int i) const { return R[i & 0xF]; }

    bool enableTrace = false;
    bool halted = false;

    SH4(Memory& mem) : memory(mem) {
        Reset();
    }

    void Reset() {
        R.fill(0);
        R_BANK.fill(0);
        FR.fill(0.0f);
        XF.fill(0.0f);

        PC = 0xA0000000;
        SR = 0x700000F0;
        GBR = VBR = SSR = SPC = SGR = DBR = 0;
        MACH = MACL = PR = 0;
        FPSCR = 0x00040001;
        FPUL = 0;
        halted = false;
    }

    void Step() {
        if (halted) return;

        /*
        static bool passedBootStub = false;
        if (PC >= 0x8C001000 && PC < 0x8D000000) passedBootStub = true;

        if (passedBootStub && PC == 0x8C00B550) {
            std::string dump;
            for (uint32_t a = 0x8C00B520; a <= 0x8C00B554; a += 2) {
                uint16_t op = memory.Read16(a);
                dump += std::format("{}{:#010x}: {:04X} ({})\n",
                    (a == PC ? ">> " : "   "), a, op, SH4Disasm::Disassemble(a, op));
            }
            uint32_t atR15 = memory.Read32(R[15]);
            std::string err = std::format(
                "At 0x8C00B550 | LastPC: {:#010x} (Op: {:#06x})\nPR: {:#010x} | SPC: {:#010x} | VBR: {:#010x}\nR15: {:#010x} | [R15]: {:#010x}\n\n{}",
                lastPC, prevOpcode, PR, SPC, VBR, R[15], atR15, dump
            );
            MessageBoxA(nullptr, err.c_str(), "Epilogue Entry Trap", MB_OK);
            halted = true;
            return;
        }
        */
        CheckInterrupts();
        memory.TickTMU(1);

        uint32_t currentPC = PC;
        uint16_t opcode = memory.Read16(currentPC);

        if (enableTrace) {
            std::string disasm = SH4Disasm::Disassemble(currentPC, opcode);
            std::string log = std::format("[{:#010x}] {:04X} : {}\n", currentPC, opcode, disasm);
            OutputDebugStringA(log.c_str());
        }

        PC += 2;
        ExecuteOpcode(opcode);

        /*
        if (memory.Read16(0x8C00C950) == 0x0321) {
            std::string dump;
            for (uint32_t a = 0x8C02ECD0; a <= 0x8C02ECFA; a += 2) {
                uint16_t op = memory.Read16(a);
                dump += std::format("{:#010x}: {:04X} ({})\n", a, op, SH4Disasm::Disassemble(a, op));
            }
            std::string msg = std::format(
                "R13: {:#010x} | R14: {:#010x} | R6: {:#010x}\n\n{}",
                R[13], R[14], R[6], dump
            );
            MessageBoxA(nullptr, msg.c_str(), "Loop Tail Dump", MB_OK);
            halted = true;
            return;
        }
         */
        lastPC = currentPC;
        prevOpcode = opcode;
    }

private:
    Memory& memory;

    uint32_t lastPC = 0;
    uint16_t prevOpcode = 0;

    std::array<uint32_t, 16> R;
    std::array<uint32_t, 8> R_BANK;

    uint32_t PC, SR, GBR, VBR, SSR, SPC, SGR, DBR;
    uint32_t MACH, MACL, PR;

    std::array<float, 16> FR;
    std::array<float, 16> XF;
    uint32_t FPSCR, FPUL;

    bool GetT() const { return (SR & 0x1) != 0; }
    void SetT(bool val) { if (val) SR |= 0x1; else SR &= ~0x1; }
    bool GetQ() const { return (SR & 0x100) != 0; }
    void SetQ(bool val) { if (val) SR |= 0x100; else SR &= ~0x100; }
    bool GetM() const { return (SR & 0x200) != 0; }
    void SetM(bool val) { if (val) SR |= 0x200; else SR &= ~0x200; }

    void SetSR(uint32_t newSR) {
        bool oldRB = (SR & (1 << 29)) != 0;
        bool newRB = (newSR & (1 << 29)) != 0;
        if (oldRB != newRB) {
            for (int i = 0; i < 8; ++i) {
                std::swap(R[i], R_BANK[i]);
            }
        }
        SR = newSR & 0x700083F3;
    }

    void SetFPSCR(uint32_t newFPSCR) {
        bool oldFR = (FPSCR & (1 << 21)) != 0;
        bool newFR = (newFPSCR & (1 << 21)) != 0;
        if (oldFR != newFR) {
            std::swap(FR, XF);
        }
        FPSCR = newFPSCR & 0x003FFFFF;
    }

    void CheckInterrupts() {
        if ((SR & (1 << 28)) != 0) return;

        uint8_t irqLevel = memory.GetPendingInterruptLevel();
        uint8_t currentMask = (SR >> 4) & 0xF;

        if (irqLevel > currentMask) {
            memory.hw.intevt = memory.GetPendingInterruptEvent();
            SPC = PC;
            SSR = SR;
            uint32_t newSR = SR | (1 << 30) | (1 << 29) | (1 << 28);
            SetSR(newSR);
            PC = VBR + 0x600;
        }
    }

    void ExecuteDelaySlot() {
        uint16_t delayOpcode = memory.Read16(PC);
        if (enableTrace) {
            std::string disasm = SH4Disasm::Disassemble(PC, delayOpcode);
            std::string log = std::format("  (delay) [{:#010x}] {:04X} : {}\n", PC, delayOpcode, disasm);
            OutputDebugStringA(log.c_str());
        }
        PC += 2;
        ExecuteOpcode(delayOpcode);
    }

    void ExecuteOpcode(uint16_t opcode) {
        uint8_t top4 = (opcode >> 12) & 0xF;
        uint8_t n = (opcode >> 8) & 0xF;
        uint8_t m = (opcode >> 4) & 0xF;
        uint8_t d4 = opcode & 0xF;
        uint8_t d8 = opcode & 0xFF;
        int8_t s8 = static_cast<int8_t>(d8);

        switch (top4) {
        case 0x0:
            switch (opcode) {

            case 0x001B: return; // SLEEP (인터럽트 대기 -> 메인 루프에서 VBlank/TMU 진행)
            case 0x00AB: return; // SYNCO (메모리 동기화 배리어)

            case 0x0008: SetT(false); return;
            case 0x0018: SetT(true); return;
            case 0x0028: MACH = MACL = 0; return;
            case 0x0048: SR &= ~0x2; return;
            case 0x0009: return;
            case 0x000B: {
                uint32_t target = PR;
                ExecuteDelaySlot();
                PC = target;
                return;
            }
            case 0x002B: {
                uint32_t target = SPC;
                SetSR(SSR);
                ExecuteDelaySlot();
                PC = target;
                return;
            }
            case 0x0019: SetQ(false); SetM(false); SetT(false); return; // DIV0U
            }
            switch (opcode & 0xF0FF) {
            case 0x0003: { uint32_t t = PC + 2 + R[n]; PR = PC + 2; ExecuteDelaySlot(); PC = t; return; } // BSRF Rn
            case 0x0023: { uint32_t t = PC + 2 + R[n]; ExecuteDelaySlot(); PC = t; return; }              // BRAF Rn
            case 0x0002: R[n] = SR; return;
            case 0x0012: R[n] = GBR; return;
            case 0x0022: R[n] = VBR; return;
            case 0x0032: R[n] = SSR; return;
            case 0x0042: R[n] = SPC; return;
            case 0x000A: R[n] = MACH; return;
            case 0x001A: R[n] = MACL; return;
            case 0x002A: R[n] = PR; return;
            case 0x005A: R[n] = FPUL; return;
            case 0x006A: R[n] = FPSCR; return;
            case 0x0029: R[n] = GetT() ? 1 : 0; return;
            case 0x003A: R[n] = SGR; return; // STC SGR, Rn
            case 0x00FA: R[n] = DBR; return; // STC DBR, Rn
            case 0x0083: { // PREF @Rn (Store Queue 전송)
                uint32_t sqAddr = R[n];
                if ((sqAddr & 0xFC000000) == 0xE0000000) {
                    bool useSQ1 = (sqAddr & 0x20) != 0;
                    uint32_t qacr = useSQ1 ? memory.hw.qacr1 : memory.hw.qacr0;
                    uint32_t destAddr = ((qacr & 0x1C) << 24) | (sqAddr & 0x03FFFFE0);
                    int baseIdx = useSQ1 ? 8 : 0;

                    for (int i = 0; i < 8; ++i) {
                        memory.Write32(destAddr + (i * 4), memory.sqBuffer[baseIdx + i]);
                    }
                }
                return;
            }
            case 0x0093:
            case 0x00A3:
            case 0x00B3:
                return;
            }

            if ((opcode & 0xF08F) == 0x0082) {
                R[n] = R_BANK[m & 0x7]; // STC Rm_BANK, Rn
                return;
            }

            switch (d4) {
            case 0x4: memory.Write8(R[0] + R[n], static_cast<uint8_t>(R[m])); return;
            case 0x5: memory.Write16(R[0] + R[n], static_cast<uint16_t>(R[m])); return;
            case 0x6: memory.Write32(R[0] + R[n], R[m]); return;
            case 0x7: MACL = R[n] * R[m]; return;
            case 0xC: R[n] = static_cast<int32_t>(static_cast<int8_t>(memory.Read8(R[0] + R[m]))); return;
            case 0xD: R[n] = static_cast<int32_t>(static_cast<int16_t>(memory.Read16(R[0] + R[m]))); return;
            case 0xE: R[n] = memory.Read32(R[0] + R[m]); return;
            case 0xF: { // MAC.L @Rm+, @Rn+
                int64_t a = static_cast<int32_t>(memory.Read32(R[m])); R[m] += 4;
                int64_t b = static_cast<int32_t>(memory.Read32(R[n])); R[n] += 4;
                int64_t mac = (static_cast<int64_t>(static_cast<int32_t>(MACH)) << 32) | MACL;
                mac += a * b;
                MACH = static_cast<uint32_t>(mac >> 32);
                MACL = static_cast<uint32_t>(mac & 0xFFFFFFFF);
                return;
            }
            }
            break;

        case 0x1:
            memory.Write32(R[n] + (d4 * 4), R[m]);
            return;

        case 0x2:
            switch (d4) {
            case 0x0: memory.Write8(R[n], static_cast<uint8_t>(R[m])); return;
            case 0x1: memory.Write16(R[n], static_cast<uint16_t>(R[m])); return;
            case 0x2: memory.Write32(R[n], R[m]); return;
            case 0x4: R[n] -= 1; memory.Write8(R[n], static_cast<uint8_t>(R[m])); return;
            case 0x5: R[n] -= 2; memory.Write16(R[n], static_cast<uint16_t>(R[m])); return;
            case 0x6: R[n] -= 4; memory.Write32(R[n], R[m]); return;
            //case 0x7: SetQ(false); SetM(false); SetT(false); return;
            case 0x7: { // DIV0S Rm, Rn
                bool q = (R[n] & 0x80000000) != 0;
                bool mBit = (R[m] & 0x80000000) != 0;
                SetQ(q);
                SetM(mBit);
                SetT(q != mBit);
                return;
            }
            case 0x8: SetT((R[n] & R[m]) == 0); return;
            case 0x9: R[n] &= R[m]; return;
            case 0xA: R[n] ^= R[m]; return;
            case 0xB: R[n] |= R[m]; return;
            case 0xC: { // CMP/STR Rm, Rn
                uint32_t tmp = R[n] ^ R[m];
                bool eq = ((tmp & 0xFF000000) == 0) ||
                    ((tmp & 0x00FF0000) == 0) ||
                    ((tmp & 0x0000FF00) == 0) ||
                    ((tmp & 0x000000FF) == 0);
                SetT(eq);
                return;
            }
            case 0xD: R[n] = (R[m] & 0xFFFF0000) | (R[n] >> 16); return;
            case 0xE: MACL = static_cast<uint32_t>(static_cast<uint16_t>(R[n])) * static_cast<uint32_t>(static_cast<uint16_t>(R[m])); return;
            case 0xF: MACL = static_cast<int32_t>(static_cast<int16_t>(R[n])) * static_cast<int32_t>(static_cast<int16_t>(R[m])); return;
            }
            break;

        case 0x3:
            switch (d4) {
            case 0x0: SetT(R[n] == R[m]); return;
            case 0x2: SetT(R[n] >= R[m]); return;
            case 0x3: SetT(static_cast<int32_t>(R[n]) >= static_cast<int32_t>(R[m])); return;

            //
            case 0x4: { // DIV1 Rm, Rn
                uint8_t oldQ = GetQ() ? 1 : 0;
                uint8_t mBit = GetM() ? 1 : 0;
                SetQ((R[n] & 0x80000000) != 0);
                R[n] = (R[n] << 1) | (GetT() ? 1 : 0);
                uint32_t tmp0 = R[n];
                bool tmp1;
                if (oldQ == mBit) {
                    R[n] -= R[m];
                    tmp1 = (R[n] > tmp0);
                }
                else {
                    R[n] += R[m];
                    tmp1 = (R[n] < tmp0);
                }
                SetQ(((GetQ() ? 1 : 0) ^ (tmp1 ? 1 : 0) ^ mBit) != 0);
                SetT(GetQ() == GetM());
                return;
            }
            //
            case 0x5: {
                uint64_t res = static_cast<uint64_t>(R[n]) * static_cast<uint64_t>(R[m]);
                MACH = static_cast<uint32_t>(res >> 32);
                MACL = static_cast<uint32_t>(res & 0xFFFFFFFF);
                return;
            }
            case 0x6: SetT(R[n] > R[m]); return;
            case 0x7: SetT(static_cast<int32_t>(R[n]) > static_cast<int32_t>(R[m])); return;
            case 0x8: R[n] -= R[m]; return;
            case 0xA: {
                uint32_t tmp1 = R[n] - R[m];
                uint32_t tmp0 = R[n];
                R[n] = tmp1 - (GetT() ? 1 : 0);
                SetT((tmp0 < tmp1) || (tmp1 < R[n]));
                return;
            }
            case 0xC: R[n] += R[m]; return;
            case 0xD: {
                int64_t res = static_cast<int64_t>(static_cast<int32_t>(R[n])) * static_cast<int64_t>(static_cast<int32_t>(R[m]));
                MACH = static_cast<uint32_t>(res >> 32);
                MACL = static_cast<uint32_t>(res & 0xFFFFFFFF);
                return;
            }
            case 0xE: {
                uint32_t tmp1 = R[n] + R[m];
                uint32_t tmp0 = R[n];
                R[n] = tmp1 + (GetT() ? 1 : 0);
                SetT((tmp0 > tmp1) || (tmp1 > R[n]));
                return;
            }
            }
            break;

        case 0x4:
            switch (opcode & 0xF0FF) {
            case 0x4000: SetT((R[n] & 0x80000000) != 0); R[n] <<= 1; return;
            case 0x4001: SetT((R[n] & 0x1) != 0); R[n] >>= 1; return;
            case 0x4020: SetT((R[n] & 0x80000000) != 0); R[n] <<= 1; return;
            case 0x4021: SetT((R[n] & 0x1) != 0); R[n] = static_cast<uint32_t>(static_cast<int32_t>(R[n]) >> 1); return;
            case 0x4004: SetT((R[n] & 0x80000000) != 0); R[n] = (R[n] << 1) | (GetT() ? 1 : 0); return;
            case 0x4005: SetT((R[n] & 0x1) != 0); R[n] = (R[n] >> 1) | (GetT() ? 0x80000000 : 0); return;
            case 0x4024: { bool oldT = GetT(); SetT((R[n] & 0x80000000) != 0); R[n] = (R[n] << 1) | (oldT ? 1 : 0); return; }
            case 0x4025: { bool oldT = GetT(); SetT((R[n] & 0x1) != 0); R[n] = (R[n] >> 1) | (oldT ? 0x80000000 : 0); return; }
            case 0x40FA: DBR = R[n]; return;                                  // LDC Rn, DBR
            case 0x40F6: DBR = memory.Read32(R[n]); R[n] += 4; return;        // LDC.L @Rn+, DBR
            case 0x40F2: R[n] -= 4; memory.Write32(R[n], DBR); return;        // STC.L DBR, @-Rn
            case 0x4032: R[n] -= 4; memory.Write32(R[n], SGR); return;        // STC.L SGR, @-Rn
            case 0x4037: SSR = memory.Read32(R[n]); R[n] += 4; return;        // LDC.L @Rn+, SSR
            case 0x4047: SPC = memory.Read32(R[n]); R[n] += 4; return;        // LDC.L @Rn+, SPC
            case 0x4033: R[n] -= 4; memory.Write32(R[n], SSR); return;        // STC.L SSR, @-Rn
            case 0x4043: R[n] -= 4; memory.Write32(R[n], SPC); return;        // STC.L SPC, @-Rn
            case 0x4008: R[n] <<= 2; return;
            case 0x4009: R[n] >>= 2; return;
            case 0x4018: R[n] <<= 8; return;
            case 0x4019: R[n] >>= 8; return;
            case 0x4028: R[n] <<= 16; return;
            case 0x4029: R[n] >>= 16; return;
            case 0x4010: R[n] -= 1; SetT(R[n] == 0); return;
            case 0x4011: SetT(static_cast<int32_t>(R[n]) >= 0); return;
            case 0x4015: SetT(static_cast<int32_t>(R[n]) > 0); return;
            case 0x400E: SetSR(R[n]); return;
            case 0x401E: GBR = R[n]; return;
            case 0x402E: VBR = R[n]; return;
            case 0x403E: SSR = R[n]; return;
            case 0x404E: SPC = R[n]; return;
            case 0x400A: MACH = R[n]; return;
            case 0x401A: MACL = R[n]; return;
            case 0x402A: PR = R[n]; return;
            case 0x405A: FPUL = R[n]; return;
            case 0x406A: SetFPSCR(R[n]); return;
            case 0x4007: SetSR(memory.Read32(R[n])); R[n] += 4; return;
            case 0x4017: GBR = memory.Read32(R[n]); R[n] += 4; return;
            case 0x4027: VBR = memory.Read32(R[n]); R[n] += 4; return;
            case 0x4006: MACH = memory.Read32(R[n]); R[n] += 4; return;
            case 0x4016: MACL = memory.Read32(R[n]); R[n] += 4; return;
            case 0x4026: PR = memory.Read32(R[n]); R[n] += 4; return;
            case 0x4056: FPUL = memory.Read32(R[n]); R[n] += 4; return;
            case 0x4066: SetFPSCR(memory.Read32(R[n])); R[n] += 4; return;
            case 0x4003: R[n] -= 4; memory.Write32(R[n], SR); return;
            case 0x4013: R[n] -= 4; memory.Write32(R[n], GBR); return;
            case 0x4023: R[n] -= 4; memory.Write32(R[n], VBR); return;
            case 0x4002: R[n] -= 4; memory.Write32(R[n], MACH); return;
            case 0x4012: R[n] -= 4; memory.Write32(R[n], MACL); return;
            case 0x4022: R[n] -= 4; memory.Write32(R[n], PR); return;
            case 0x4052: R[n] -= 4; memory.Write32(R[n], FPUL); return;
            case 0x4062: R[n] -= 4; memory.Write32(R[n], FPSCR); return;
            case 0x402B: { uint32_t t = R[n]; ExecuteDelaySlot(); PC = t; return; }
            case 0x400B: { uint32_t t = R[n]; PR = PC + 2; ExecuteDelaySlot(); PC = t; return; }
            case 0x401B: { // TAS.B @Rn
                uint8_t val = memory.Read8(R[n]);
                SetT(val == 0);
                memory.Write8(R[n], val | 0x80);
                return;
            }
            }

            if ((opcode & 0xF08F) == 0x408E) {
                R_BANK[m & 0x7] = R[n]; // LDC Rn, Rm_BANK
                return;
            }
            if ((opcode & 0xF08F) == 0x4087) {
                R_BANK[m & 0x7] = memory.Read32(R[n]); // LDC.L @Rn+, Rm_BANK
                R[n] += 4;
                return;
            }
            if ((opcode & 0xF08F) == 0x4083) {
                R[n] -= 4;
                memory.Write32(R[n], R_BANK[m & 0x7]); // STC.L Rm_BANK, @-Rn
                return;
            }

            if (d4 == 0xC) {
                int32_t s = static_cast<int32_t>(R[m]);
                if (s >= 0) R[n] <<= (s & 0x1F);
                else if ((s & 0x1F) == 0) R[n] = (static_cast<int32_t>(R[n]) < 0) ? 0xFFFFFFFF : 0;
                else R[n] = static_cast<uint32_t>(static_cast<int32_t>(R[n]) >> ((~s & 0x1F) + 1));
                return;
            }
            if (d4 == 0xD) {
                int32_t s = static_cast<int32_t>(R[m]);
                if (s >= 0) R[n] <<= (s & 0x1F);
                else if ((s & 0x1F) == 0) R[n] = 0;
                else R[n] >>= ((~s & 0x1F) + 1);
                return;
            }
            if (d4 == 0xF) { // MAC.W @Rm+, @Rn+
                int32_t a = static_cast<int16_t>(memory.Read16(R[m])); R[m] += 2;
                int32_t b = static_cast<int16_t>(memory.Read16(R[n])); R[n] += 2;
                int64_t mac = (static_cast<int64_t>(static_cast<int32_t>(MACH)) << 32) | MACL;
                mac += static_cast<int64_t>(a) * static_cast<int64_t>(b);
                MACH = static_cast<uint32_t>(mac >> 32);
                MACL = static_cast<uint32_t>(mac & 0xFFFFFFFF);
                return;
            }
            break;

        case 0x5:
            R[n] = memory.Read32(R[m] + (d4 * 4));
            return;

        case 0x6:
            switch (d4) {
            case 0x0: R[n] = static_cast<int32_t>(static_cast<int8_t>(memory.Read8(R[m]))); return;
            case 0x1: R[n] = static_cast<int32_t>(static_cast<int16_t>(memory.Read16(R[m]))); return;
            case 0x2: R[n] = memory.Read32(R[m]); return;
            case 0x3: R[n] = R[m]; return;
            case 0x4: { uint32_t v = static_cast<int32_t>(static_cast<int8_t>(memory.Read8(R[m]))); if (n != m) R[m] += 1; R[n] = v; return; }
            case 0x5: { uint32_t v = static_cast<int32_t>(static_cast<int16_t>(memory.Read16(R[m]))); if (n != m) R[m] += 2; R[n] = v; return; }
            case 0x6: { uint32_t v = memory.Read32(R[m]); if (n != m) R[m] += 4; R[n] = v; return; }
            case 0x7: R[n] = ~R[m]; return;
            case 0x8: R[n] = (R[m] & 0xFFFF0000) | ((R[m] & 0xFF) << 8) | ((R[m] >> 8) & 0xFF); return;
            case 0x9: R[n] = (R[m] >> 16) | (R[m] << 16); return;
            case 0xA: { // NEGC Rm, Rn
                uint32_t tmp = 0 - R[m];
                uint32_t res = tmp - (GetT() ? 1 : 0);
                bool borrow = (0 < tmp) || (tmp < res);
                R[n] = res;
                SetT(borrow);
                return;
            }
            case 0xB: R[n] = static_cast<uint32_t>(-static_cast<int32_t>(R[m])); return;
            case 0xC: R[n] = static_cast<uint8_t>(R[m]); return;
            case 0xD: R[n] = static_cast<uint16_t>(R[m]); return;
            case 0xE: R[n] = static_cast<int8_t>(R[m]); return;
            case 0xF: R[n] = static_cast<int16_t>(R[m]); return;
            }
            break;

        case 0x7:
            R[n] += static_cast<int32_t>(s8);
            return;

        case 0x8:
            switch (n) {
            case 0x0: memory.Write8(R[m] + d4, static_cast<uint8_t>(R[0])); return;
            case 0x1: memory.Write16(R[m] + d4 * 2, static_cast<uint16_t>(R[0])); return;
            case 0x4: R[0] = static_cast<int32_t>(static_cast<int8_t>(memory.Read8(R[m] + d4))); return;
            case 0x5: R[0] = static_cast<int32_t>(static_cast<int16_t>(memory.Read16(R[m] + d4 * 2))); return;
            case 0x8: SetT(R[0] == static_cast<uint32_t>(static_cast<int32_t>(s8))); return;
            case 0x9: if (GetT()) PC = PC + 2 + (s8 * 2); return;
            case 0xB: if (!GetT()) PC = PC + 2 + (s8 * 2); return;
            case 0xD: if (GetT()) { uint32_t t = PC + 2 + (s8 * 2); ExecuteDelaySlot(); PC = t; } return;
            case 0xF: if (!GetT()) { uint32_t t = PC + 2 + (s8 * 2); ExecuteDelaySlot(); PC = t; } return;
            }
            break;

        case 0x9: {
            uint32_t addr = (PC + 2) + (d8 * 2);
            R[n] = static_cast<int32_t>(static_cast<int16_t>(memory.Read16(addr)));
            return;
        }

        case 0xA: {
            int16_t disp12 = opcode & 0xFFF;
            if (disp12 & 0x800) disp12 |= 0xF000;
            uint32_t t = PC + 2 + (disp12 * 2);
            ExecuteDelaySlot();
            PC = t;
            return;
        }

        case 0xB: {
            int16_t disp12 = opcode & 0xFFF;
            if (disp12 & 0x800) disp12 |= 0xF000;
            uint32_t t = PC + 2 + (disp12 * 2);
            PR = PC + 2;
            ExecuteDelaySlot();
            PC = t;
            return;
        }

        case 0xC:
            switch (n) {
            case 0x0: memory.Write8(GBR + d8, static_cast<uint8_t>(R[0])); return;
            case 0x1: memory.Write16(GBR + d8 * 2, static_cast<uint16_t>(R[0])); return;
            case 0x2: memory.Write32(GBR + d8 * 4, R[0]); return;
            case 0x4: R[0] = static_cast<int32_t>(static_cast<int8_t>(memory.Read8(GBR + d8))); return;
            case 0x5: R[0] = static_cast<int32_t>(static_cast<int16_t>(memory.Read16(GBR + d8 * 2))); return;
            case 0x6: R[0] = memory.Read32(GBR + d8 * 4); return;
            case 0x7: R[0] = ((PC + 2) & 0xFFFFFFFC) + (d8 * 4); return;
            case 0x8: SetT((R[0] & d8) == 0); return;
            case 0x9: R[0] &= d8; return;
            case 0xA: R[0] ^= d8; return;
            case 0xB: R[0] |= d8; return;
            case 0xC: { // TST.B #imm, @(R0, GBR)
                uint8_t v = memory.Read8(GBR + R[0]);
                SetT((v & d8) == 0);
                return;
            }
            case 0xD: { // AND.B #imm, @(R0, GBR)
                uint32_t a = GBR + R[0];
                memory.Write8(a, memory.Read8(a) & d8);
                return;
            }
            case 0xE: { // XOR.B #imm, @(R0, GBR)
                uint32_t a = GBR + R[0];
                memory.Write8(a, memory.Read8(a) ^ d8);
                return;
            }
            case 0xF: { // OR.B #imm, @(R0, GBR)
                uint32_t a = GBR + R[0];
                memory.Write8(a, memory.Read8(a) | d8);
                return;
            }
            }
            break;

        case 0xD: {
            uint32_t addr = ((PC + 2) & 0xFFFFFFFC) + (d8 * 4);
            R[n] = memory.Read32(addr);
            return;
        }

        case 0xE:
            R[n] = static_cast<int32_t>(s8);
            return;

        case 0xF:
            if (opcode == 0xFBFD) {
                FPSCR ^= (1 << 21);
                std::swap(FR, XF);
                return;
            }
            if (opcode == 0xF3FD) {
                FPSCR ^= (1 << 20);
                return;
            }
            if ((opcode & 0xF1FF) == 0xF0FD) { // FSCA FPUL, DRn (sin/cos)
                uint8_t reg = n & 0xE;
                float angle = static_cast<float>(FPUL & 0xFFFF) * (6.283185307179586f / 65536.0f);
                FR[reg] = std::sin(angle);
                FR[reg + 1] = std::cos(angle);
                return;
            }
            if ((opcode & 0xF3FF) == 0xF1FD) { // FTRV XMTRX, FVn (4x4 행렬 변환)
                uint8_t vn = n & 0xC;
                float v0 = FR[vn], v1 = FR[vn + 1], v2 = FR[vn + 2], v3 = FR[vn + 3];
                FR[vn + 0] = XF[0] * v0 + XF[4] * v1 + XF[8] * v2 + XF[12] * v3;
                FR[vn + 1] = XF[1] * v0 + XF[5] * v1 + XF[9] * v2 + XF[13] * v3;
                FR[vn + 2] = XF[2] * v0 + XF[6] * v1 + XF[10] * v2 + XF[14] * v3;
                FR[vn + 3] = XF[3] * v0 + XF[7] * v1 + XF[11] * v2 + XF[15] * v3;
                return;
            }

            switch (opcode & 0xF0FF) {
            case 0xF08D: FR[n] = 0.0f; return;
            case 0xF09D: FR[n] = 1.0f; return;
            case 0xF00D: std::memcpy(&FR[n], &FPUL, 4); return;
            case 0xF01D: std::memcpy(&FPUL, &FR[n], 4); return;
            case 0xF02D: FR[n] = static_cast<float>(static_cast<int32_t>(FPUL)); return;
            case 0xF03D: FPUL = static_cast<uint32_t>(static_cast<int32_t>(FR[n])); return;
            case 0xF04D: FR[n] = -FR[n]; return;
            case 0xF05D: FR[n] = std::fabs(FR[n]); return;
            case 0xF06D: FR[n] = std::sqrt(FR[n]); return;
            case 0xF07D: FR[n] = 1.0f / std::sqrt(FR[n]); return; // FSRRA FRn
            case 0xF0ED: { // FIPR FVm, FVn (벡터 내적)
                uint8_t vn = n & 0xC;
                uint8_t vm = (n & 0x3) << 2;
                FR[vn + 3] = FR[vm] * FR[vn] + FR[vm + 1] * FR[vn + 1] +
                    FR[vm + 2] * FR[vn + 2] + FR[vm + 3] * FR[vn + 3];
                return;
            }
            }

            auto getFPtr = [&](uint8_t idx) -> float* {
                return (idx & 1) ? &XF[idx & 0xE] : &FR[idx & 0xE];
                };
            bool sz = (FPSCR & (1 << 20)) != 0;

            switch (d4) {
            case 0x0: FR[n] += FR[m]; return;
            case 0x1: FR[n] -= FR[m]; return;
            case 0x2: FR[n] *= FR[m]; return;
            case 0x3: FR[n] /= FR[m]; return;
            case 0x4: SetT(FR[n] == FR[m]); return;
            case 0x5: SetT(FR[n] > FR[m]); return;
            case 0x6: { // FMOV @(R0, Rm), FRn / DRn / XDn
                uint32_t addr = R[0] + R[m];
                if (sz) {
                    float* dst = getFPtr(n);
                    uint32_t lo = memory.Read32(addr);
                    uint32_t hi = memory.Read32(addr + 4);
                    std::memcpy(&dst[1], &lo, 4);
                    std::memcpy(&dst[0], &hi, 4);
                }
                else {
                    uint32_t v = memory.Read32(addr);
                    std::memcpy(&FR[n], &v, 4);
                }
                return;
            }
            case 0x7: { // FMOV FRm / DRm / XDm, @(R0, Rn)
                uint32_t addr = R[0] + R[n];
                if (sz) {
                    float* src = getFPtr(m);
                    uint32_t lo, hi;
                    std::memcpy(&lo, &src[1], 4);
                    std::memcpy(&hi, &src[0], 4);
                    memory.Write32(addr, lo);
                    memory.Write32(addr + 4, hi);
                }
                else {
                    uint32_t v;
                    std::memcpy(&v, &FR[m], 4);
                    memory.Write32(addr, v);
                }
                return;
            }
            case 0x8: { // FMOV @Rm, FRn / DRn / XDn
                if (sz) {
                    float* dst = getFPtr(n);
                    uint32_t lo = memory.Read32(R[m]);
                    uint32_t hi = memory.Read32(R[m] + 4);
                    std::memcpy(&dst[1], &lo, 4);
                    std::memcpy(&dst[0], &hi, 4);
                }
                else {
                    uint32_t v = memory.Read32(R[m]);
                    std::memcpy(&FR[n], &v, 4);
                }
                return;
            }
            case 0x9: { // FMOV @Rm+, FRn / DRn / XDn
                if (sz) {
                    float* dst = getFPtr(n);
                    uint32_t lo = memory.Read32(R[m]);
                    uint32_t hi = memory.Read32(R[m] + 4);
                    std::memcpy(&dst[1], &lo, 4);
                    std::memcpy(&dst[0], &hi, 4);
                    R[m] += 8;
                }
                else {
                    uint32_t v = memory.Read32(R[m]);
                    std::memcpy(&FR[n], &v, 4);
                    R[m] += 4;
                }
                return;
            }
            case 0xA: { // FMOV FRm / DRm / XDm, @Rn
                if (sz) {
                    float* src = getFPtr(m);
                    uint32_t lo, hi;
                    std::memcpy(&lo, &src[1], 4);
                    std::memcpy(&hi, &src[0], 4);
                    memory.Write32(R[n], lo);
                    memory.Write32(R[n] + 4, hi);
                }
                else {
                    uint32_t v;
                    std::memcpy(&v, &FR[m], 4);
                    memory.Write32(R[n], v);
                }
                return;
            }
            case 0xB: { // FMOV FRm / DRm / XDm, @-Rn
                if (sz) {
                    float* src = getFPtr(m);
                    uint32_t lo, hi;
                    std::memcpy(&lo, &src[1], 4);
                    std::memcpy(&hi, &src[0], 4);
                    R[n] -= 4; memory.Write32(R[n], hi);
                    R[n] -= 4; memory.Write32(R[n], lo);
                }
                else {
                    R[n] -= 4;
                    uint32_t v;
                    std::memcpy(&v, &FR[m], 4);
                    memory.Write32(R[n], v);
                }
                return;
            }
            case 0xC: { // FMOV FRm / DRm / XDm, FRn / DRn / XDn
                if (sz) {
                    float* src = getFPtr(m);
                    float* dst = getFPtr(n);
                    dst[0] = src[0];
                    dst[1] = src[1];
                }
                else {
                    FR[n] = FR[m];
                }
                return;
            }
            case 0xE: FR[n] += FR[0] * FR[m]; return;
            }

            break;
        }

        std::string err = std::format(
            "[HALT] PC: {:#010x}, Opcode: {:#06x} ({})\nLastPC: {:#010x} | PR: {:#010x}",
            PC - 2, opcode, SH4Disasm::Disassemble(PC - 2, opcode), lastPC, PR
        );
        MessageBoxA(nullptr, err.c_str(), "SH4 HALT", MB_OK);
        halted = true;
    }
};