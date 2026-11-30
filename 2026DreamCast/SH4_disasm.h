#pragma once
#include <cstdint>
#include <string>
#include <format>

class SH4Disasm {
public:
    static std::string Disassemble(uint32_t pc, uint16_t opcode) {
        uint8_t top4 = (opcode >> 12) & 0xF;
        uint8_t n = (opcode >> 8) & 0xF;
        uint8_t m = (opcode >> 4) & 0xF;
        uint8_t d4 = opcode & 0xF;
        uint8_t d8 = opcode & 0xFF;
        int8_t s8 = static_cast<int8_t>(d8);

        switch (top4) {
        case 0x0:
            if (opcode == 0x0009) return "NOP";
            if (opcode == 0x000B) return "RTS";
            if (opcode == 0x002B) return "RTE";
            if ((opcode & 0xF0FF) == 0x0002) return std::format("STC SR, R{}", n);
            if ((opcode & 0xF0FF) == 0x002A) return std::format("STS PR, R{}", n);
            if ((opcode & 0xF0FF) == 0x0083) return std::format("PREF @R{}", n);
            break;

        case 0x1:
            return std::format("MOV.L R{}, @({:#x}, R{})", m, d4 * 4, n);

        case 0x2:
            switch (d4) {
            case 0x0: return std::format("MOV.B R{}, @R{}", m, n);
            case 0x1: return std::format("MOV.W R{}, @R{}", m, n);
            case 0x2: return std::format("MOV.L R{}, @R{}", m, n);
            case 0x6: return std::format("MOV.L R{}, @-R{}", m, n);
            case 0x8: return std::format("TST R{}, R{}", m, n);
            case 0x9: return std::format("AND R{}, R{}", m, n);
            case 0xA: return std::format("XOR R{}, R{}", m, n);
            case 0xB: return std::format("OR R{}, R{}", m, n);
            }
            break;

        case 0x3:
            switch (d4) {
            case 0x0: return std::format("CMP/EQ R{}, R{}", m, n);
            case 0x2: return std::format("CMP/HS R{}, R{}", m, n);
            case 0x3: return std::format("CMP/GE R{}, R{}", m, n);
            case 0x6: return std::format("CMP/HI R{}, R{}", m, n);
            case 0x7: return std::format("CMP/GT R{}, R{}", m, n);
            case 0x8: return std::format("SUB R{}, R{}", m, n);
            case 0xC: return std::format("ADD R{}, R{}", m, n);
            }
            break;

        case 0x4:
            if ((opcode & 0xF0FF) == 0x400E) return std::format("LDC R{}, SR", n);
            if ((opcode & 0xF0FF) == 0x402A) return std::format("LDS R{}, PR", n);
            if ((opcode & 0xF0FF) == 0x402B) return std::format("JMP @R{}", n);
            if ((opcode & 0xF0FF) == 0x400B) return std::format("JSR @R{}", n);
            if ((opcode & 0xF0FF) == 0x4015) return std::format("CMP/PL R{}", n);
            if ((opcode & 0xF0FF) == 0x4011) return std::format("CMP/PZ R{}", n);
            if ((opcode & 0xF0FF) == 0x4010) return std::format("DT R{}", n);
            break;

        case 0x5:
            return std::format("MOV.L @({:#x}, R{}), R{}", d4 * 4, m, n);

        case 0x6:
            switch (d4) {
            case 0x0: return std::format("MOV.B @R{}, R{}", m, n);
            case 0x1: return std::format("MOV.W @R{}, R{}", m, n);
            case 0x2: return std::format("MOV.L @R{}, R{}", m, n);
            case 0x3: return std::format("MOV R{}, R{}", m, n);
            case 0x6: return std::format("MOV.L @R{}+, R{}", m, n);
            case 0xC: return std::format("EXTU.B R{}, R{}", m, n);
            case 0xD: return std::format("EXTU.W R{}, R{}", m, n);
            case 0xE: return std::format("EXTS.B R{}, R{}", m, n);
            case 0xF: return std::format("EXTS.W R{}, R{}", m, n);
            }
            break;

        case 0x7:
            return std::format("ADD #{}, R{}", static_cast<int>(s8), n);

        case 0x8:
            switch (n) {
            case 0x8: return std::format("CMP/EQ #{}, R0", static_cast<int>(s8));
            case 0x9: return std::format("BT {:#010x}", pc + 4 + (s8 * 2));
            case 0xB: return std::format("BF {:#010x}", pc + 4 + (s8 * 2));
            case 0xD: return std::format("BT/S {:#010x}", pc + 4 + (s8 * 2));
            case 0xF: return std::format("BF/S {:#010x}", pc + 4 + (s8 * 2));
            }
            break;

        case 0x9:
            return std::format("MOV.W @({:#x}, PC), R{}", d8 * 2, n);

        case 0xA: {
            int16_t disp12 = opcode & 0xFFF;
            if (disp12 & 0x800) disp12 |= 0xF000;
            return std::format("BRA {:#010x}", pc + 4 + (disp12 * 2));
        }

        case 0xB: {
            int16_t disp12 = opcode & 0xFFF;
            if (disp12 & 0x800) disp12 |= 0xF000;
            return std::format("BSR {:#010x}", pc + 4 + (disp12 * 2));
        }

        case 0xD:
            return std::format("MOV.L @({:#x}, PC), R{}", d8 * 4, n);

        case 0xE:
            return std::format("MOV #{}, R{}", static_cast<int>(s8), n);
        }

        return std::format("UNKNOWN ({:#06x})", opcode);
    }
};
