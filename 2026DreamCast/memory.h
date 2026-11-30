#pragma once
#include "TA.h"
#include "Maple.h"
#include <cstdint>
#include <vector>
#include <string>
#include <fstream>
#include <unordered_map>

#include "GDROM.h"

struct HardwareState {

    // PowerVR2 YUV422 변환기 (Sofdec 동영상용)
    uint32_t ta_yuv_tex_base = 0; // 0x005F8148
    uint32_t ta_yuv_tex_ctrl = 0; // 0x005F814C
    uint32_t ta_yuv_tex_cnt = 0; // 0x005F8150
    uint8_t  yuvBuf[512] = {};
    uint32_t yuvBufIdx = 0;

    // AICA 사운드 동기화 카운터
    uint32_t aica_mslct = 0; // 0x00702808
    uint32_t aica_sampleCnt = 0; // 0x0070280C (CA)

    uint8_t  gd_postReadCmds[32] = {};
    int      gd_postReadCount = 0;

    char     gd_ipHeader[17] = "NONE"; // FAD 45150 첫 16바이트("SEGA SEGAKATANA ") 검증용

    uint32_t sb_gdstard = 0;   // 0x005F74F4: GD-DMA 종료 주소
    uint32_t sb_gdlend = 0;    // 0x005F74F8: GD-DMA 실제 전송 바이트 수

    uint32_t gd_lastFad = 0;
    uint32_t gd_lastCnt = 0;
    uint32_t gd_dmaCalls = 0;

    // GD-ROM 디버그 로그
    uint8_t  gd_lastCmds[16] = {};
    int      gd_cmdCount = 0;
    uint32_t gd_readCalls = 0;

    uint8_t gd_features = 0; // 0x005F7084 쓰기값 (Bit 0: 1=DMA, 0=PIO)

    uint32_t fb_x_clip = 0; // 0x005F8068: X 클리핑 범위 (상위 16비트 = maxX)

    // GD-ROM DMA 레지스터 (0x005F7404 ~ 0x005F7418)
    uint32_t sb_gdstar = 0;
    uint32_t sb_gdlen = 0;
    uint32_t sb_gddir = 0;
    uint32_t sb_gden = 0;
    uint32_t sb_gdst = 0;
    uint32_t gd_readFad = 0;
    uint32_t gd_readCount = 0;
    uint8_t  gd_pioBuf[4096] = {}; // 기존 256 -> 4096으로 확장 (TOC 408B / 섹터 2048B 수용)


    // GD-ROM 상태 머신 & PIO 버퍼
    uint8_t  gd_status = 0x50;      // 0x005F7018 / 0x005F709C (DRDY | DSC)
    uint8_t  gd_error = 0x00;       // 0x005F7084
    uint8_t  gd_ireason = 0x03;     // 0x005F7088 (CoD | IO)
    uint8_t  gd_secnum = 0x06;      // 0x005F708C (0x06 = No Disc)
    uint16_t gd_byteCount = 0;      // 0x005F7090 / 0x005F7094
    uint16_t gd_packet[6] = {};
    int      gd_packetWords = 0;
    
    int      gd_pioIdx = 0;
    int      gd_pioLen = 0;
    bool     gd_pioWrite = false;

    // CH2 DMA (SH4 DMAC Ch2 + Holly SB_C2D)
    uint32_t dmac_sar2 = 0;    // 0xFFA00020
    uint32_t dmac_dmatcr2 = 0; // 0xFFA00028
    uint32_t dmac_chcr2 = 0;   // 0xFFA0002C
    uint32_t sb_c2dstat = 0;   // 0x005F6800 (목적지 주소: 0x10000000=TA, 0x11000000=VRAM 등)
    uint32_t sb_c2dlen = 0;    // 0x005F6804 (전송 바이트 길이)
    uint32_t sb_c2dst = 0;     // 0x005F6808 (1 쓰기 시 DMA 시작)


    uint32_t sb_iml2ext = 0;
    uint32_t sb_iml4ext = 0;
    uint32_t sb_iml6ext = 0;

    // GD-ROM 패킷/응답 버퍼
  
   

    
   

    // SH-4 BSC 포트 레지스터
    uint32_t pctra = 0;                  // 0xFF80002C: Port A 제어 레지스터
    uint32_t pdtra = 0;                  // 0xFF800030: Port A 데이터 레지스터

    // PowerVR2 레지스터
    uint32_t pvr_id = 0x17FD11DB;
    uint32_t pvr_rev = 0x00000011;
    uint32_t fb_r_ctrl = 0x00000005;
    uint32_t fb_w_ctrl = 0;
    uint32_t fb_r_sof1 = 0x00000000;
    uint32_t fb_r_sof2 = 0x00000000;
    uint32_t fb_r_size = (479 << 10) | 319;
    uint32_t spg_status = 0;
    uint32_t isp_backgnd_d = 0;          // 0x005F8088: 배경 깊이(Depth) 값
    uint32_t isp_backgnd_t = 0;          // 0x005F808C: 배경 폴리곤 태그 주소 및 오프셋
    uint32_t text_control = 0;           // 0x005F80E4: Stride 텍스처 가로 폭 제어

    // Holly 시스템 & 인터럽트 레지스터
    uint32_t sb_istnrm = 0;
    uint32_t sb_istext = 0;
    uint32_t sb_isterr = 0;
    uint32_t sb_iml2nrm = 0;
    uint32_t sb_iml4nrm = 0;
    uint32_t sb_iml6nrm = 0;
    uint32_t sb_rev = 0x0000000B;
    uint32_t sb_ffst = 0;

    // SH-4 내부 제어, Store Queue, TMU 레지스터
    uint32_t ccr = 0;
    uint32_t intevt = 0;                 // 0xFF000028: 인터럽트 이벤트 코드
    uint32_t qacr0 = 0;
    uint32_t qacr1 = 0;
    uint32_t intc_ipra = 0;
    uint8_t  tmu_tstr = 0;
    uint32_t tmu_tcor[3] = { 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF };
    uint32_t tmu_tcnt[3] = { 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF };
    uint16_t tmu_tcr[3] = { 0, 0, 0 };
};

class Memory {
public:
    static constexpr size_t BIOS_SIZE = 2 * 1024 * 1024;
    static constexpr size_t FLASH_SIZE = 128 * 1024;
    static constexpr size_t RAM_SIZE = 16 * 1024 * 1024;
    static constexpr size_t VRAM_SIZE = 8 * 1024 * 1024;
    static constexpr size_t ARAM_SIZE = 2 * 1024 * 1024;

   

    mutable uint32_t lastHWRead = 0;
    uint32_t lastHWWrite = 0;

    HardwareState hw;
    TileAccelerator ta;
    MapleBus maple;
    std::vector<uint8_t> vram;
    uint32_t sqBuffer[16] = {};

    GDROM gdrom;

    Memory() {
        bios.resize(BIOS_SIZE, 0);
        flash.resize(FLASH_SIZE, 0xFF);
        ram.resize(RAM_SIZE, 0);
        vram.resize(VRAM_SIZE, 0);
        aram.resize(ARAM_SIZE, 0);
        cacheRam.resize(16 * 1024, 0);
    
        std::ifstream flashFile("dc_flash.bin", std::ios::binary);
        if (flashFile.is_open()) {
            flashFile.read(reinterpret_cast<char*>(flash.data()), FLASH_SIZE);
        }
        else {
            // Factory Partition (0x1A000 / 0x1A0A0): "00" + Region('1'=USA) + Lang('1'=EN) + Broadcast('0'=NTSC)
            const char factoryInfo[5] = { '0', '0', '1', '1', '0' };
            std::memcpy(&flash[0x1A000], factoryInfo, 5);
            std::memcpy(&flash[0x1A0A0], factoryInfo, 5);
        }
    }



    bool LoadBIOS(const std::string& filepath) {
        std::ifstream file(filepath, std::ios::binary | std::ios::ate);
        if (!file.is_open() || file.tellg() != BIOS_SIZE) return false;
        file.seekg(0, std::ios::beg);
        return static_cast<bool>(file.read(reinterpret_cast<char*>(bios.data()), BIOS_SIZE));
    }

    void TickTMU(uint32_t cycles) {
        for (int i = 0; i < 3; ++i) {
            if (hw.tmu_tstr & (1 << i)) {
                if (hw.tmu_tcnt[i] <= cycles) {
                    hw.tmu_tcnt[i] = hw.tmu_tcor[i];
                    hw.tmu_tcr[i] |= 0x0100;
                }
                else {
                    hw.tmu_tcnt[i] -= cycles;
                }
            }
        }
    }

    void TriggerVBlank() {
        hw.sb_istnrm |= (1 << 3) | (1 << 4);
        hw.spg_status ^= (1 << 13);
    }

    uint8_t GetPendingInterruptLevel() const {
        if ((hw.sb_istnrm & hw.sb_iml6nrm) || (hw.sb_istext & hw.sb_iml6ext)) return 6;
        if ((hw.sb_istnrm & hw.sb_iml4nrm) || (hw.sb_istext & hw.sb_iml4ext)) return 4;
        if ((hw.sb_istnrm & hw.sb_iml2nrm) || (hw.sb_istext & hw.sb_iml2ext)) return 2;
        if ((hw.tmu_tcr[0] & 0x0120) == 0x0120) return (hw.intc_ipra >> 12) & 0xF;
        return 0;
    }

    uint32_t GetPendingInterruptEvent() const {
        if ((hw.sb_istnrm & hw.sb_iml6nrm) || (hw.sb_istext & hw.sb_iml6ext)) return 0x320;
        if ((hw.sb_istnrm & hw.sb_iml4nrm) || (hw.sb_istext & hw.sb_iml4ext)) return 0x360;
        if ((hw.sb_istnrm & hw.sb_iml2nrm) || (hw.sb_istext & hw.sb_iml2ext)) return 0x3A0;
        if ((hw.tmu_tcr[0] & 0x0120) == 0x0120) return 0x400;
        return 0;
    }

    uint32_t MaskAddress(uint32_t addr) const {
        if (addr >= 0xE0000000) return addr;
        return addr & 0x1FFFFFFF;
    }

    uint8_t Read8(uint32_t addr) const {
        uint32_t paddr = MaskAddress(addr);

        if (IsVRAM(paddr)) return vram[paddr & (VRAM_SIZE - 1)];

        if (paddr >= 0x0C000000 && paddr < 0x10000000) return ram[(paddr - 0x0C000000) & (RAM_SIZE - 1)];
        if (paddr < BIOS_SIZE) return bios[paddr];
        if (paddr >= 0x00200000 && paddr < 0x00200000 + FLASH_SIZE) return flash[paddr - 0x00200000];
        if (paddr >= 0x00800000 && paddr < 0x00A00000) return aram[(paddr - 0x00800000) & (ARAM_SIZE - 1)];
        if (paddr >= 0x04000000 && paddr < 0x06000000) return vram[(paddr - 0x04000000) & (VRAM_SIZE - 1)];
        if (paddr >= 0x1C000000 && paddr < 0x1C004000) return cacheRam[paddr & 0x3FFF];
        if (paddr == 0xFFD80004) return hw.tmu_tstr;
        return static_cast<uint8_t>(ReadHW32(paddr));
    }

    uint16_t Read16(uint32_t addr) const {
        uint32_t paddr = MaskAddress(addr);
        if (IsVRAM(paddr)) return *reinterpret_cast<const uint16_t*>(&vram[paddr & (VRAM_SIZE - 2)]);
        if (paddr >= 0x0C000000 && paddr < 0x10000000) return *reinterpret_cast<const uint16_t*>(&ram[(paddr - 0x0C000000) & (RAM_SIZE - 2)]);
        if (paddr < BIOS_SIZE) return *reinterpret_cast<const uint16_t*>(&bios[paddr]);
        if (paddr >= 0x00200000 && paddr < 0x00200000 + FLASH_SIZE) return *reinterpret_cast<const uint16_t*>(&flash[paddr - 0x00200000]);
        if (paddr >= 0x00800000 && paddr < 0x00A00000) return *reinterpret_cast<const uint16_t*>(&aram[(paddr - 0x00800000) & (ARAM_SIZE - 2)]);
        if (paddr >= 0x04000000 && paddr < 0x06000000) return *reinterpret_cast<const uint16_t*>(&vram[(paddr - 0x04000000) & (VRAM_SIZE - 2)]);
        if (paddr >= 0x1C000000 && paddr < 0x1C004000) return *reinterpret_cast<const uint16_t*>(&cacheRam[paddr & 0x3FFF]);
        if (paddr == 0xFFD00004) return static_cast<uint16_t>(hw.intc_ipra);
        if (paddr == 0xFFD80010) return hw.tmu_tcr[0];
        if (paddr == 0xFFD8001C) return hw.tmu_tcr[1];
        if (paddr == 0xFFD80028) return hw.tmu_tcr[2];
        return static_cast<uint16_t>(ReadHW32(paddr));
    }

    uint32_t Read32(uint32_t addr) const {
        if (addr >= 0xE0000000 && addr < 0xE4000000) return sqBuffer[(addr >> 2) & 0xF];

        uint32_t paddr = MaskAddress(addr);
        if (IsVRAM(paddr)) return *reinterpret_cast<const uint32_t*>(&vram[paddr & (VRAM_SIZE - 4)]);
        if (paddr >= 0x0C000000 && paddr < 0x10000000) return *reinterpret_cast<const uint32_t*>(&ram[(paddr - 0x0C000000) & (RAM_SIZE - 4)]);
        if (paddr < BIOS_SIZE) return *reinterpret_cast<const uint32_t*>(&bios[paddr]);
        if (paddr >= 0x00200000 && paddr < 0x00200000 + FLASH_SIZE) return *reinterpret_cast<const uint32_t*>(&flash[paddr - 0x00200000]);
        if (paddr >= 0x00800000 && paddr < 0x00A00000) return *reinterpret_cast<const uint32_t*>(&aram[(paddr - 0x00800000) & (ARAM_SIZE - 4)]);
        if (paddr >= 0x04000000 && paddr < 0x06000000) return *reinterpret_cast<const uint32_t*>(&vram[(paddr - 0x04000000) & (VRAM_SIZE - 4)]);
        if (paddr >= 0x1C000000 && paddr < 0x1C004000) return *reinterpret_cast<const uint32_t*>(&cacheRam[paddr & 0x3FFF]);
        return ReadHW32(paddr);
    }

    void Write8(uint32_t addr, uint8_t value) {
        uint32_t paddr = MaskAddress(addr);
        if (IsVRAM(paddr)) { vram[paddr & (VRAM_SIZE - 1)] = value; return; }

        if (paddr >= 0x0C000000 && paddr < 0x10000000) { ram[(paddr - 0x0C000000) & (RAM_SIZE - 1)] = value; return; }
        if (paddr >= 0x00800000 && paddr < 0x00A00000) { aram[(paddr - 0x00800000) & (ARAM_SIZE - 1)] = value; return; }
        if (paddr >= 0x04000000 && paddr < 0x06000000) { vram[(paddr - 0x04000000) & (VRAM_SIZE - 1)] = value; return; }
        if (paddr >= 0x1C000000 && paddr < 0x1C004000) { cacheRam[paddr & 0x3FFF] = value; return; }
        if (paddr == 0xFFD80004) { hw.tmu_tstr = value; return; }
        WriteHW32(paddr, value);
    }

    void Write16(uint32_t addr, uint16_t value) {
        uint32_t paddr = MaskAddress(addr);
        if (IsVRAM(paddr)) { *reinterpret_cast<uint16_t*>(&vram[paddr & (VRAM_SIZE - 2)]) = value; return; }
        if (paddr >= 0x0C000000 && paddr < 0x10000000) { *reinterpret_cast<uint16_t*>(&ram[(paddr - 0x0C000000) & (RAM_SIZE - 2)]) = value; return; }
        if (paddr >= 0x00800000 && paddr < 0x00A00000) { *reinterpret_cast<uint16_t*>(&aram[(paddr - 0x00800000) & (ARAM_SIZE - 2)]) = value; return; }
        if (paddr >= 0x04000000 && paddr < 0x06000000) { *reinterpret_cast<uint16_t*>(&vram[(paddr - 0x04000000) & (VRAM_SIZE - 2)]) = value; return; }
        if (paddr >= 0x1C000000 && paddr < 0x1C004000) { *reinterpret_cast<uint16_t*>(&cacheRam[paddr & 0x3FFF]) = value; return; }
        if (paddr == 0xFFD00004) { hw.intc_ipra = value; return; }
        if (paddr == 0xFFD80010) { hw.tmu_tcr[0] = value; return; }
        if (paddr == 0xFFD8001C) { hw.tmu_tcr[1] = value; return; }
        if (paddr == 0xFFD80028) { hw.tmu_tcr[2] = value; return; }
        WriteHW32(paddr, value);
    }

    void Write32(uint32_t addr, uint32_t value) {
        if (addr >= 0xE0000000 && addr < 0xE4000000) {
            sqBuffer[(addr >> 2) & 0xF] = value;
            return;
        }

        uint32_t paddr = MaskAddress(addr);

        //
        if (paddr >= 0x10000000 && paddr < 0x10800000) {
            uint32_t irqBit = ta.WriteFIFO32(value);
            if (irqBit) hw.sb_istnrm |= irqBit;
            return;
        }
        if (paddr >= 0x10800000 && paddr < 0x11000000) {
            WriteYUVWord(value);
            return;
        }

        //
        if (IsVRAM(paddr)) { *reinterpret_cast<uint32_t*>(&vram[paddr & (VRAM_SIZE - 4)]) = value; return; }
        if (paddr >= 0x0C000000 && paddr < 0x10000000) { *reinterpret_cast<uint32_t*>(&ram[(paddr - 0x0C000000) & (RAM_SIZE - 4)]) = value; return; }

        

        if (paddr >= 0x00800000 && paddr < 0x00A00000) { *reinterpret_cast<uint32_t*>(&aram[(paddr - 0x00800000) & (ARAM_SIZE - 4)]) = value; return; }
        if (paddr >= 0x04000000 && paddr < 0x06000000) { *reinterpret_cast<uint32_t*>(&vram[(paddr - 0x04000000) & (VRAM_SIZE - 4)]) = value; return; }
        if (paddr >= 0x1C000000 && paddr < 0x1C004000) { *reinterpret_cast<uint32_t*>(&cacheRam[paddr & 0x3FFF]) = value; return; }
        WriteHW32(paddr, value);
    }

private:

    static bool IsVRAM(uint32_t paddr) {
        return (paddr >= 0x04000000 && paddr < 0x06000000) ||
            (paddr >= 0x11000000 && paddr < 0x11800000) ||
            (paddr >= 0x13000000 && paddr < 0x13800000);
    }

    
    void WriteYUVWord(uint32_t data) {
        bool isYUV422 = ((hw.ta_yuv_tex_ctrl >> 16) & 1) != 0;
        uint32_t mbBytes = isYUV422 ? 512 : 384;

        for (int b = 0; b < 4; ++b) {
            hw.yuvBuf[hw.yuvBufIdx++] = (data >> (b * 8)) & 0xFF;
            if (hw.yuvBufIdx >= mbBytes) {
                hw.yuvBufIdx = 0;

                uint32_t uBlocks = (hw.ta_yuv_tex_ctrl & 0x3F) + 1;
                uint32_t vBlocks = ((hw.ta_yuv_tex_ctrl >> 8) & 0x3F) + 1;
                uint32_t totalMB = uBlocks * vBlocks;
                uint32_t mbIdx = hw.ta_yuv_tex_cnt;
                uint32_t mbX = mbIdx % uBlocks;
                uint32_t mbY = mbIdx / uBlocks;
                uint32_t stridePixels = uBlocks * 16;
                uint32_t base = hw.ta_yuv_tex_base & 0x007FFFFF;

                for (uint32_t py = 0; py < 16; ++py) {
                    for (uint32_t px = 0; px < 16; px += 2) {
                        uint16_t texel0, texel1;
                        if (isYUV422) {
                            uint32_t off = (py * 16 + px) * 2;
                            texel0 = hw.yuvBuf[off] | (hw.yuvBuf[off + 1] << 8);
                            texel1 = hw.yuvBuf[off + 2] | (hw.yuvBuf[off + 3] << 8);
                        }
                        else {
                            // YUV420: U(64B) -> V(64B) -> Y 8x8 블록 4개(256B)
                            uint32_t uvOff = (py / 2) * 8 + (px / 2);
                            uint8_t u = hw.yuvBuf[uvOff];
                            uint8_t v = hw.yuvBuf[64 + uvOff];
                            uint32_t yBlock = ((py >= 8) ? 2 : 0) + ((px >= 8) ? 1 : 0);
                            uint32_t yOff = 128 + yBlock * 64 + (py & 7) * 8 + (px & 7);
                            texel0 = (static_cast<uint16_t>(u) << 8) | hw.yuvBuf[yOff];
                            texel1 = (static_cast<uint16_t>(v) << 8) | hw.yuvBuf[yOff + 1];
                        }

                        uint32_t dstPx = (mbY * 16 + py) * stridePixels + (mbX * 16 + px);
                        uint32_t addr = (base + dstPx * 2) & (VRAM_SIZE - 4);
                        *reinterpret_cast<uint16_t*>(&vram[addr]) = texel0;
                        *reinterpret_cast<uint16_t*>(&vram[addr + 2]) = texel1;
                    }
                }

                hw.ta_yuv_tex_cnt++;
                if (hw.ta_yuv_tex_cnt >= totalMB) {
                    hw.ta_yuv_tex_cnt = 0;
                    hw.sb_istnrm |= (1 << 6); // End of DMA - YUV 완료 인터럽트
                }
            }
        }
    }


 

    void TryExecuteGDDMA() {
        if ((hw.sb_gdst & 1) == 0 || (hw.sb_gden & 1) == 0 || !gdrom.discLoaded || hw.gd_readCount == 0) {
            return;
        }

        hw.gd_dmaCalls++;
        uint32_t dst = hw.sb_gdstar;
        uint32_t remaining = hw.sb_gdlen;
        uint32_t transferred = 0;
        uint8_t secBuf[2048];

        while (remaining > 0 && hw.gd_readCount > 0) {
            uint32_t curFad = hw.gd_readFad++;
            gdrom.ReadSector2048(curFad, secBuf);
            if (curFad == 45150) {
                std::memcpy(hw.gd_ipHeader, secBuf, 16);
                hw.gd_ipHeader[16] = '\0';
            }
            hw.gd_readCount--;

            uint32_t copyLen = (remaining < 2048) ? remaining : 2048;
            for (uint32_t i = 0; i < copyLen; ++i) {
                Write8(dst + i, secBuf[i]);
            }
            dst += copyLen;
            remaining -= copyLen;
            transferred += copyLen;
        }

        hw.sb_gdstar = dst;
        hw.sb_gdstard = dst;
        hw.sb_gdlend = transferred;
        hw.sb_gdlen = remaining;
        hw.sb_gdst = 0;

        if (hw.gd_readCount == 0) {
            hw.gd_status = 0x50;  // DRDY | DSC (전송 완료)
            hw.gd_ireason = 0x03; // CoD | IO
            hw.sb_istext |= 1;    // GD-ROM 완료 인터럽트
        }
        hw.sb_istnrm |= (1 << 14); // End of GD-DMA 인터럽트
    }

    std::vector<uint8_t> bios;
    std::vector<uint8_t> flash;
    std::vector<uint8_t> ram;
    std::vector<uint8_t> aram;
    std::vector<uint8_t> cacheRam;
    mutable std::unordered_map<uint32_t, uint32_t> genericRegs;

    uint32_t ReadHW32(uint32_t paddr) const {
        lastHWRead = paddr;

        switch (paddr) {

       // case 0x005F6800: return hw.sb_c2dstat;
       // case 0x005F6804: return hw.sb_c2dlen;
       // case 0x005F6808: return hw.sb_c2dst;
        case 0x005F8148: return hw.ta_yuv_tex_base;
        case 0x005F814C: return hw.ta_yuv_tex_ctrl;
        case 0x005F8150: return hw.ta_yuv_tex_cnt;

        case 0x00702808: return hw.aica_mslct;
        case 0x0070280C: { // AICA CA (Sofdec 오디오 진행 위치 동기화)
            const_cast<HardwareState&>(hw).aica_sampleCnt = (hw.aica_sampleCnt + 16) & 0x7FFF;
            return hw.aica_sampleCnt;
        }
       // case 0x00710000: return 0x00005F00;
       // case 0x00710004: return 0x00000000;

            // CH2 DMA 상태 읽기
        case 0x005F6800: return hw.sb_c2dstat;
        case 0x005F6804: return hw.sb_c2dlen;
        case 0x005F6808: return hw.sb_c2dst;

            // AICA RTC (실시간 시계 - Katana 초기화 통과용)
        case 0x00710000: return 0x00005F00;
        case 0x00710004: return 0x00000000;

        case 0x005F74F4: return hw.sb_gdstard;
        case 0x005F74F8: return hw.sb_gdlend;

        case 0x005F7404: return hw.sb_gdstar;
        case 0x005F7408: return hw.sb_gdlen;
        case 0x005F740C: return hw.sb_gddir;
        case 0x005F7414: return hw.sb_gden;
        case 0x005F7418: return hw.sb_gdst;

        case 0x005F6914: return hw.sb_iml2ext;
        case 0x005F6924: return hw.sb_iml4ext;
        case 0x005F6934: return hw.sb_iml6ext;
        case 0x005F7090: return hw.gd_byteCount & 0xFF;        // Byte Count Low
        case 0x005F7094: return (hw.gd_byteCount >> 8) & 0xFF; // Byte Count High
        case 0x005F709C: { // Status 읽기 시 GD-ROM 인터럽트 자동 해제
            const_cast<HardwareState&>(hw).sb_istext &= ~1;
            return hw.gd_status;
        }
            // SH-4 BSC (SDRAM / Video Cable)
        case 0xFF800028: {
            static uint32_t rfcr = 0;
            rfcr = (rfcr + 16) & 0x3FF;
            return rfcr;
        }
        case 0xFF80002C: return hw.pctra;
        case 0xFF800030: {
            static uint32_t pdtraToggle = 0;
            pdtraToggle ^= 0x3;
            return pdtraToggle; // 하위 2비트: 0 <-> 3 토글, 비트 8~9: 0 (VGA 640x480)
        }

                       // SH-4 내부 제어 & TMU
        case 0xFF00001C: return hw.ccr;
        case 0xFF000028: return hw.intevt;
        case 0xFF000038: return hw.qacr0;
        case 0xFF00003C: return hw.qacr1;
        case 0xFFD80008: return hw.tmu_tcor[0];
        case 0xFFD8000C: return hw.tmu_tcnt[0];
        case 0xFFD80014: return hw.tmu_tcor[1];
        case 0xFFD80018: return hw.tmu_tcnt[1];
        case 0xFFD80020: return hw.tmu_tcor[2];
        case 0xFFD80024: return hw.tmu_tcnt[2];

            // Holly 시스템 & 인터럽트
        case 0x005F688C: return hw.sb_ffst;
        case 0x005F689C: return hw.sb_rev;
        case 0x005F6900: return hw.sb_istnrm;
        case 0x005F6904: return hw.sb_istext;
        case 0x005F6908: return hw.sb_isterr;
        case 0x005F6910: return hw.sb_iml2nrm;
        case 0x005F6920: return hw.sb_iml4nrm;
        case 0x005F6930: return hw.sb_iml6nrm;

            // Maple Bus
        case 0x005F6C04: return maple.mdstar;
        case 0x005F6C14: return maple.mden;
        case 0x005F6C18: return 0;

            // GD-ROM
        case 0x005F7018: return hw.gd_status;
        //case 0x005F7080: return 0x00000000;
        

        case 0x005F7080: { // GD-ROM PIO Data Read (16-bit)
            auto& mhw = const_cast<HardwareState&>(hw);
            if ((mhw.gd_status & 0x08) && !mhw.gd_pioWrite && mhw.gd_pioIdx < mhw.gd_pioLen) {
                uint16_t lo = mhw.gd_pioBuf[mhw.gd_pioIdx++];
                uint16_t hi = (mhw.gd_pioIdx < mhw.gd_pioLen) ? mhw.gd_pioBuf[mhw.gd_pioIdx++] : 0;
                if (mhw.gd_pioIdx >= mhw.gd_pioLen) {
                    if (mhw.gd_readCount > 0) {
                        // 다음 섹터 이어서 적재
                        gdrom.ReadSector2048(mhw.gd_readFad++, mhw.gd_pioBuf);
                        mhw.gd_readCount--;
                        mhw.gd_pioIdx = 0;
                        mhw.gd_pioLen = 2048;
                        mhw.gd_byteCount = 2048;
                        mhw.gd_status = 0x58;  // DRQ 유지
                        mhw.gd_ireason = 0x02;
                    }
                    else {
                        mhw.gd_status = 0x50;  // DRDY | DSC (전송 완료)
                        mhw.gd_ireason = 0x03; // CoD | IO
                    }
                    mhw.sb_istext |= 1;
                }
                return lo | (hi << 8);
            }
            return 0;
        }

        case 0x005F7084: return hw.gd_error;
        case 0x005F7088: return hw.gd_ireason;
        case 0x005F708C: return hw.gd_secnum;
       // case 0x005F709C: return hw.gd_status;
        case 0x005F74E4: return 0x001FFFFF;

            // AICA 사운드 칩
        case 0x00702800: return 0x00000000;
        case 0x00702804: return 0x59000000;
        case 0x00702C00: return 0x00000001;

            // PowerVR2
        case 0x005F8000: return hw.pvr_id;
        case 0x005F8004: return hw.pvr_rev;
        case 0x005F8044: return hw.fb_r_ctrl;
        case 0x005F8048: return hw.fb_w_ctrl;
        case 0x005F8050: return hw.fb_r_sof1;
        case 0x005F8054: return hw.fb_r_sof2;
        case 0x005F805C: return hw.fb_r_size;
        case 0x005F8088: return hw.isp_backgnd_d;
        case 0x005F808C: return hw.isp_backgnd_t;
        case 0x005F80E4: return hw.text_control;
        //case 0x005F810C: return hw.spg_status;
        case 0x005F810C: { // SPG_STATUS (Bit 9~0: Scanline, 11: Blank, 12: HSync, 13: VSync)
            static uint32_t spgLine = 0;
            spgLine = (spgLine + 1) % 525;
            uint32_t status = spgLine & 0x3FF;
            if (spgLine >= 480) status |= (1 << 13) | (1 << 11); // VSync & Blank
            if (spgLine & 1)    status |= (1 << 12);             // HSync
            return status;
        }
        }

        auto it = genericRegs.find(paddr);
        return (it != genericRegs.end()) ? it->second : 0;
    }

    void WriteHW32(uint32_t paddr, uint32_t value) {
        lastHWWrite = paddr;

        switch (paddr) {

        case 0x005F8144: // TA_LIST_INIT (새 씬 초기화 시 이전 BIOS 3D 배치도 비움)
            if (value & 0x80000000) {
                ta.ClearFrame();
                ta.renderBatches.clear();
            }
            return;
        case 0x005F8148: hw.ta_yuv_tex_base = value; hw.yuvBufIdx = 0; return;
        case 0x005F814C: hw.ta_yuv_tex_ctrl = value; hw.yuvBufIdx = 0; return;
        case 0x005F8150: hw.ta_yuv_tex_cnt = 0; hw.yuvBufIdx = 0; return;
        case 0x00702808: hw.aica_mslct = value; return;

        case 0xFFA00020: hw.dmac_sar2 = value; return;
        case 0xFFA00028: hw.dmac_dmatcr2 = value; return;
        case 0xFFA0002C: hw.dmac_chcr2 = value; return;
        case 0x005F6800: hw.sb_c2dstat = value; return;
        case 0x005F6804: hw.sb_c2dlen = value; return;
        case 0x005F6808: // SB_C2DST (CH2 DMA 시작)
            if (value & 1) {
                uint32_t src = hw.dmac_sar2;
                uint32_t dst = hw.sb_c2dstat;
                uint32_t len = hw.sb_c2dlen;
                for (uint32_t i = 0; i < len; i += 4) {
                    uint32_t data = Read32(src + i);
                    if ((dst & 0x1F000000) == 0x10000000) {
                        // TA FIFO 전송
                        uint32_t irqBit = ta.WriteFIFO32(data);
                        if (irqBit) hw.sb_istnrm |= irqBit;
                    }
                    else {
                        // VRAM 등 일반 목적지 전송
                        Write32(dst + i, data);
                    }
                }
                hw.dmac_sar2 += len;
                hw.sb_c2dstat += len;
                hw.sb_c2dlen = 0;
                hw.sb_c2dst = 0;
                hw.sb_istnrm |= (1 << 19); // End of DMA - Ch2-DMA 인터럽트
            }
            return;

        case 0x005F6914: hw.sb_iml2ext = value; return;
        case 0x005F6924: hw.sb_iml4ext = value; return;
        case 0x005F6934: hw.sb_iml6ext = value; return;


            // GD-ROM DMA 레지스터 쓰기
        case 0x005F7404: hw.sb_gdstar = value; return;
        case 0x005F7408: hw.sb_gdlen = value; return;
        case 0x005F740C: hw.sb_gddir = value; return;
        case 0x005F7414: hw.sb_gden = value; return;

        case 0x005F7418: // SB_GDST (GD-DMA 시작/대기)
            hw.sb_gdst = value & 1;
            TryExecuteGDDMA();
            return;
               

        case 0xFF80002C: hw.pctra = value; return;
        case 0xFF800030: hw.pdtra = value; return;
        case 0xFF00001C: hw.ccr = value; return;
        case 0xFF000028: hw.intevt = value; return;
        case 0xFF000038: hw.qacr0 = value; return;
        case 0xFF00003C: hw.qacr1 = value; return;
        case 0xFFD80008: hw.tmu_tcor[0] = value; return;
        case 0xFFD8000C: hw.tmu_tcnt[0] = value; return;
        case 0xFFD80014: hw.tmu_tcor[1] = value; return;
        case 0xFFD80018: hw.tmu_tcnt[1] = value; return;
        case 0xFFD80020: hw.tmu_tcor[2] = value; return;
        case 0xFFD80024: hw.tmu_tcnt[2] = value; return;

        case 0x005F6900: hw.sb_istnrm &= ~value; return;
        case 0x005F6904: hw.sb_istext &= ~value; return;
        case 0x005F6908: hw.sb_isterr &= ~value; return;
        case 0x005F6910: hw.sb_iml2nrm = value; return;
        case 0x005F6920: hw.sb_iml4nrm = value; return;
        case 0x005F6930: hw.sb_iml6nrm = value; return;

        case 0x005F6C04: maple.mdstar = value; return;
        case 0x005F6C14: maple.mden = value; return;
        case 0x005F6C18:
            if (value & 1) {
                maple.ExecuteDMA(ram, RAM_SIZE - 1);
                hw.sb_istnrm |= (1 << 12);
            }
            return;

     
        case 0x005F7084: hw.gd_features = static_cast<uint8_t>(value); return;

        case 0x005F8014: { // STARTRENDER
            uint32_t maxX = (hw.fb_x_clip >> 16) & 0x7FF;
            bool isMainScreen = (maxX == 0 || maxX >= 319); // 640x480 메인 화면만 출력
            if (isMainScreen) {
                ta.StartRender();
            }
            else {
                ta.ClearFrame(); // 오프스크린(RTT) 패스는 메인 스냅샷을 건드리지 않고 비움
            }
            hw.sb_istnrm |= (1 << 2) | (1 << 7) | (1 << 8) | (1 << 9) | (1 << 21);
            return;
        }
        
        case 0x005F8044: hw.fb_r_ctrl = value; return;
        case 0x005F8048: hw.fb_w_ctrl = value; return;
        case 0x005F8050: hw.fb_r_sof1 = value & 0x007FFFFF; return;
        case 0x005F8054: hw.fb_r_sof2 = value & 0x007FFFFF; return;
        case 0x005F805C: hw.fb_r_size = value; return;
        case 0x005F8088: hw.isp_backgnd_d = value; return;
        case 0x005F808C: hw.isp_backgnd_t = value; return;
        case 0x005F80E4: hw.text_control = value; return;

        case 0x005F8068: hw.fb_x_clip = value; return;

            // GD-ROM 명령 및 12바이트(6워드) 패킷 수신
        case 0x005F709C: // Command
            if ((value & 0xFF) == 0xA0) { // PACKET 명령 -> DRQ 활성화
                hw.gd_status = 0x58;      // DRDY | DSC | DRQ
                hw.gd_ireason = 0x01;     // CoD=1, IO=0 (패킷 수신 대기)
                hw.gd_packetWords = 0;
            }
            else { // 0x08(Reset), 0xEF(Set Features) 등 즉시 완료
                hw.gd_status = 0x50;
                hw.gd_error = 0x00;
                hw.gd_ireason = 0x03;
                hw.gd_secnum = gdrom.discLoaded ? 0x82 : 0x06; // 디스크 로드 상태 유지
                hw.sb_istext |= 1;
            }
            return;

       
            //
        

        case 0x005F7080: { // GD-ROM Packet / PIO Data Write (16-bit)
            if ((hw.gd_status & 0x08) == 0) return;

            // SET_MODE 등의 PIO 쓰기 데이터 수신 중
            if (hw.gd_pioWrite) {
                hw.gd_pioIdx += 2;
                if (hw.gd_pioIdx >= hw.gd_pioLen) {
                    hw.gd_pioWrite = false;
                    hw.gd_status = 0x50;
                    hw.gd_ireason = 0x03;
                    hw.sb_istext |= 1;
                }
                return;
            }

            // 12바이트(6워드) SPI 패킷 수신
            hw.gd_packet[hw.gd_packetWords++] = static_cast<uint16_t>(value);
            if (hw.gd_packetWords < 6) return;
            hw.gd_packetWords = 0;
           

            //
            uint8_t cmd = hw.gd_packet[0] & 0xFF;
            hw.gd_lastCmds[hw.gd_cmdCount & 15] = cmd;
            hw.gd_cmdCount++;
            if (hw.gd_readCalls > 0 && hw.gd_postReadCount < 32) {
                hw.gd_postReadCmds[hw.gd_postReadCount++] = cmd;
            }
            //
            
            uint8_t reqLen = hw.gd_packet[2] & 0xFF; // 패킷 바이트 4 = 요청 길이
            std::memset(hw.gd_pioBuf, 0, sizeof(hw.gd_pioBuf));
            hw.gd_pioIdx = 0;
            hw.gd_pioWrite = false;

            switch (cmd) {
            case 0x00: // TEST_UNIT (디스크 없음 응답)
                if (gdrom.discLoaded) {
                    hw.gd_status = 0x50;  // DRDY | DSC (정상)
                    hw.gd_error = 0x00;
                    hw.gd_ireason = 0x03;
                    hw.gd_secnum = 0x82;  // GD-ROM (0x80) | Pause (0x02)
                }
                else {
                    hw.gd_status = 0x51;  // ERR
                    hw.gd_error = 0x20;   // Sense Key 2 (Not Ready)
                    hw.gd_ireason = 0x03;
                    hw.gd_secnum = 0x06;  // No Disc
                }
                break;

            case 0x10: // REQ_STAT (드라이브 상태 10바이트 반환)
                hw.gd_pioLen = (reqLen > 0) ? reqLen : 10;
                if (gdrom.discLoaded) {
                    hw.gd_pioBuf[0] = 0x02; // Pause (대기)
                    hw.gd_pioBuf[1] = 0x80; // Disc Format: GD-ROM (0x80)
                    hw.gd_pioBuf[2] = 0x41; // Ctrl/ADR: Data
                    hw.gd_pioBuf[3] = 0x01; // Track 1
                    hw.gd_pioBuf[4] = 0x01; // Index 1
                    hw.gd_pioBuf[5] = 0x00; // FAD High
                    hw.gd_pioBuf[6] = 0x00; // FAD Mid
                    hw.gd_pioBuf[7] = 0x96; // FAD Low (150)
                }
                else {
                    hw.gd_pioBuf[0] = 0x06; // No Disc / Open
                }
                hw.gd_byteCount = static_cast<uint16_t>(hw.gd_pioLen);
                hw.gd_status = 0x58;    // DRDY | DSC | DRQ
                hw.gd_ireason = 0x02;   // IO=1, CoD=0 (호스트 읽기)
                break;

            
            case 0x11: { // REQ_MODE (드라이브 모드/식별 정보 반환)
                static const uint8_t modeData[32] = {
                    0x00, 0x00, 0x00, 0x00, 0x00, 0xB4, 0x19, 0x00,
                    0x00, 0x08, 'S',  'E',  ' ',  ' ',  ' ',  ' ',
                    ' ',  ' ',  'R',  'e',  'v',  ' ',  '6',  '.',
                    '4',  '2',  'G',  'D',  '-',  'R',  'O',  'M'
                };
                uint8_t* p = reinterpret_cast<uint8_t*>(hw.gd_packet);
                uint8_t offset = p[2];
                uint8_t len = (p[4] > 0) ? p[4] : 10;
                for (int i = 0; i < len && (offset + i) < 32; ++i) {
                    hw.gd_pioBuf[i] = modeData[offset + i];
                }
                hw.gd_pioLen = len;
                hw.gd_byteCount = len;
                hw.gd_status = 0x58;
                hw.gd_ireason = 0x02;
                break;
            }

            case 0x12: // SET_MODE (호스트가 데이터 쓰기)
                if (reqLen > 0) {
                    hw.gd_pioLen = reqLen;
                    hw.gd_pioWrite = true;
                    hw.gd_byteCount = reqLen;
                    hw.gd_status = 0x58;
                    hw.gd_ireason = 0x00; // IO=0, CoD=0 (호스트 쓰기)
                }
                else {
                    hw.gd_status = 0x50;
                    hw.gd_ireason = 0x03;
                }
                break;

            case 0x13: // REQ_ERROR (센스 에러 정보 반환)
                hw.gd_pioLen = (reqLen > 0) ? reqLen : 10;
                hw.gd_pioBuf[0] = 0xF0;
                if (gdrom.discLoaded) {
                    hw.gd_pioBuf[2] = 0x00; // Sense Key: No Sense
                    hw.gd_pioBuf[8] = 0x00; // ASC: No Additional Sense
                }
                else {
                    hw.gd_pioBuf[2] = 0x02; // Sense Key: Not Ready
                    hw.gd_pioBuf[8] = 0x3A; // ASC: Medium Not Present
                }
                hw.gd_byteCount = static_cast<uint16_t>(hw.gd_pioLen);
                hw.gd_status = 0x58;
                hw.gd_ireason = 0x02;
                break;

            
            case 0x14: { // GET_TOC
                bool highDensity = ((hw.gd_packet[0] >> 8) & 1) != 0;
                uint8_t* p = reinterpret_cast<uint8_t*>(hw.gd_packet);
                uint16_t maxLen = (static_cast<uint16_t>(p[3]) << 8) | p[4];
                if (maxLen == 0 || maxLen > 408) maxLen = 408;
                gdrom.BuildTOC(hw.gd_pioBuf, highDensity);
                hw.gd_pioLen = maxLen;
                hw.gd_byteCount = maxLen;
                hw.gd_status = 0x58;
                hw.gd_ireason = 0x02;
                break;
            }

            case 0x15: { // GET_SES
                uint8_t ses = (hw.gd_packet[0] >> 8) & 0xFF;
                hw.gd_pioLen = 6;
                hw.gd_pioBuf[0] = 0x02; // Pause
                if (ses == 0) {
                    hw.gd_pioBuf[2] = 2; // 총 2세션
                    hw.gd_pioBuf[3] = (gdrom.leadOutFAD >> 16) & 0xFF;
                    hw.gd_pioBuf[4] = (gdrom.leadOutFAD >> 8) & 0xFF;
                    hw.gd_pioBuf[5] = gdrom.leadOutFAD & 0xFF;
                }
                else {
                    uint32_t fad = (ses == 1) ? 150 : 45150;
                    hw.gd_pioBuf[2] = (ses == 1) ? 1 : 3;
                    hw.gd_pioBuf[3] = (fad >> 16) & 0xFF;
                    hw.gd_pioBuf[4] = (fad >> 8) & 0xFF;
                    hw.gd_pioBuf[5] = fad & 0xFF;
                }
                hw.gd_byteCount = 6;
                hw.gd_status = 0x58;
                hw.gd_ireason = 0x02;
                break;
            }
            case 0x30: { // CD_READ
                hw.gd_readCalls++;
                hw.gd_postReadCount = 0; // 이 읽기 직후부터 32개 명령 추적 시작
                uint8_t* p = reinterpret_cast<uint8_t*>(hw.gd_packet);
                uint32_t fad = (p[2] << 16) | (p[3] << 8) | p[4];
                uint32_t cnt = (p[8] << 16) | (p[9] << 8) | p[10];
                hw.gd_readFad = fad;
                hw.gd_readCount = cnt;
                hw.gd_lastFad = fad;
                hw.gd_lastCnt = cnt;

                if (hw.gd_features & 1) { // DMA 모드
                    hw.gd_status = 0x58;
                    hw.gd_ireason = 0x02;
                    TryExecuteGDDMA(); // 이미 SB_GDST가 1로 대기 중이면 즉시 실행
                }
                else { // PIO 모드
                    gdrom.ReadSector2048(hw.gd_readFad++, hw.gd_pioBuf);
                    if (fad == 45150) {
                        std::memcpy(hw.gd_ipHeader, hw.gd_pioBuf, 16);
                        hw.gd_ipHeader[16] = '\0';
                    }
                    if (hw.gd_readCount > 0) hw.gd_readCount--;
                    hw.gd_pioIdx = 0;
                    hw.gd_pioLen = 2048;
                    hw.gd_byteCount = 2048;
                    hw.gd_status = 0x58;
                    hw.gd_ireason = 0x02;
                }
                break;
            }

            case 0x70: // GD-ROM 보안 인증 명령 1
                hw.gd_status = 0x50;
                hw.gd_ireason = 0x03;
                break;

            case 0x71: { // GD-ROM 보안 인증 명령 2 (PIO 응답)
                uint8_t* p = reinterpret_cast<uint8_t*>(hw.gd_packet);
                uint16_t maxLen = (static_cast<uint16_t>(p[3]) << 8) | p[4];
                if (maxLen == 0 || maxLen > sizeof(hw.gd_pioBuf)) maxLen = 32;
                hw.gd_pioLen = maxLen;
                hw.gd_byteCount = maxLen;
                hw.gd_status = 0x58;
                hw.gd_ireason = 0x02;
                break;
            }
            case 0x40: { // GET_SCD (서브코드 상태 반환)
                uint8_t* p = reinterpret_cast<uint8_t*>(hw.gd_packet);
                uint8_t format = p[1] & 0x0F;
                uint16_t maxLen = (static_cast<uint16_t>(p[3]) << 8) | p[4];
                if (maxLen == 0) maxLen = (format == 1) ? 14 : 100;
                if (maxLen > sizeof(hw.gd_pioBuf)) maxLen = sizeof(hw.gd_pioBuf);

                hw.gd_pioBuf[0] = 0x00;
                hw.gd_pioBuf[1] = 0x15; // Audio Status: No current audio status
                hw.gd_pioBuf[2] = (maxLen >> 8) & 0xFF;
                hw.gd_pioBuf[3] = maxLen & 0xFF;

                if (format == 1 && maxLen >= 14) { // Q-Channel Subcode
                    uint32_t fad = (hw.gd_readFad >= 150) ? hw.gd_readFad : 45150;
                    hw.gd_pioBuf[4] = 0x41; // Ctrl/ADR: Data
                    hw.gd_pioBuf[5] = (fad >= 45150) ? 0x03 : 0x01; // Track 번호
                    hw.gd_pioBuf[6] = 0x01; // Index 1
                    hw.gd_pioBuf[7] = 0x00;
                    hw.gd_pioBuf[8] = (fad >> 16) & 0xFF;
                    hw.gd_pioBuf[9] = (fad >> 8) & 0xFF;
                    hw.gd_pioBuf[10] = fad & 0xFF;
                }

                hw.gd_pioLen = maxLen;
                hw.gd_byteCount = maxLen;
                hw.gd_status = 0x58;  // DRDY | DSC | DRQ
                hw.gd_ireason = 0x02; // IO=1, CoD=0 (호스트 읽기)
                break;
            }
            default: // 기타 명령 (0x70, 0x71 등) 정상 완료
                hw.gd_status = 0x50;
                hw.gd_ireason = 0x03;
                break;
            }
            hw.sb_istext |= 1;
            return;
        }



            //


        }

        // 유효한 MMIO 대역만 genericRegs에 저장
        if ((paddr >= 0x005F0000 && paddr < 0x00800000) || (paddr >= 0xFF000000 && paddr < 0xFFA00000)) {
            genericRegs[paddr] = value;
        }
    }
};