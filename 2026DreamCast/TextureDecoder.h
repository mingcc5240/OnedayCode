#pragma once
#include <cstdint>
#include <vector>

class TextureDecoder {
public:
    static uint32_t GetTwiddledIndex(uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
        uint32_t index = 0;
        uint32_t shift = 0;
        uint32_t maxDim = (width > height) ? width : height;

        for (uint32_t bit = 1; bit < maxDim; bit <<= 1) {
            if (bit < height) {
                index |= ((y & bit) ? 1 : 0) << shift++;
            }
            if (bit < width) {
                index |= ((x & bit) ? 1 : 0) << shift++;
            }
        }
        return index;
    }

    static uint32_t ConvertTexel16ToRGBA8888(uint16_t texel, uint8_t pixelFormat) {
        uint8_t a = 255, r = 255, g = 255, b = 255;

        switch (pixelFormat) {
        case 0: // ARGB1555
            a = (texel & 0x8000) ? 255 : 0;
            r = ((texel >> 10) & 0x1F) * 255 / 31;
            g = ((texel >> 5)  & 0x1F) * 255 / 31;
            b = (texel & 0x1F) * 255 / 31;
            break;

        case 1: // RGB565
            a = 255;
            r = ((texel >> 11) & 0x1F) * 255 / 31;
            g = ((texel >> 5)  & 0x3F) * 255 / 63;
            b = (texel & 0x1F) * 255 / 31;
            break;

        case 2: // ARGB4444
            a = ((texel >> 12) & 0xF) * 17;
            r = ((texel >> 8)  & 0xF) * 17;
            g = ((texel >> 4)  & 0xF) * 17;
            b = (texel & 0xF) * 17;
            break;

        default: // 폴백 (RGB565)
            a = 255;
            r = ((texel >> 11) & 0x1F) * 255 / 31;
            g = ((texel >> 5)  & 0x3F) * 255 / 63;
            b = (texel & 0x1F) * 255 / 31;
            break;
        }

        return (a << 24) | (b << 16) | (g << 8) | r;
    }

    static std::vector<uint32_t> DecodeTexture(
        const std::vector<uint8_t>& vram,
        uint32_t vramOffset,
        uint32_t width,
        uint32_t height,
        uint32_t strideWidth,
        uint8_t pixelFormat,
        bool isTwiddled,
        bool isVQ
    ) {
        std::vector<uint32_t> out(width * height, 0xFFFFFFFF);
        uint32_t vramMask = static_cast<uint32_t>(vram.size() - 2);

        if (isVQ) {
            // VQ 압축 텍스처: 앞 2048바이트는 256개의 2x2 텍셀 코드북, 이후는 Twiddled 인덱스 맵
            uint32_t codebookAddr = vramOffset;
            uint32_t indexMapAddr = vramOffset + 2048;
            uint32_t halfW = width / 2;
            uint32_t halfH = height / 2;

            for (uint32_t y = 0; y < height; ++y) {
                for (uint32_t x = 0; x < width; ++x) {
                    uint32_t blockIdx = GetTwiddledIndex(x / 2, y / 2, halfW, halfH);
                    uint8_t code = vram[(indexMapAddr + blockIdx) & (vram.size() - 1)];

                    // 2x2 블록 내부 오프셋 (PowerVR2 VQ 블록은 열 우선 순서: (x&1)*2 + (y&1))
                    uint32_t subPixel = ((x & 1) * 2) + (y & 1);
                    uint32_t texelAddr = (codebookAddr + (code * 8) + (subPixel * 2)) & vramMask;
                    uint16_t texel = *reinterpret_cast<const uint16_t*>(&vram[texelAddr]);

                    out[y * width + x] = ConvertTexel16ToRGBA8888(texel, pixelFormat);
                }
            }
            return out;
        }

        // YUV422 텍스처 (pixelFormat == 3): 가로 2픽셀(4바이트)이 U, V를 공유
        if (pixelFormat == 3 && !isTwiddled) {
            uint32_t rowStride = (strideWidth > 0) ? strideWidth : width;
            for (uint32_t y = 0; y < height; ++y) {
                for (uint32_t x = 0; x < width; x += 2) {
                    uint32_t addr = (vramOffset + (y * rowStride + x) * 2) & (vram.size() - 4);
                    uint16_t t0 = *reinterpret_cast<const uint16_t*>(&vram[addr]);
                    uint16_t t1 = *reinterpret_cast<const uint16_t*>(&vram[addr + 2]);

                    int y0 = (t0 & 0xFF) - 16;
                    int u = ((t0 >> 8) & 0xFF) - 128;
                    int y1 = (t1 & 0xFF) - 16;
                    int v = ((t1 >> 8) & 0xFF) - 128;

                    auto yuvToRGBA = [&](int yy) -> uint32_t {
                        int c = (yy < 0) ? 0 : yy;
                        int r = std::clamp((298 * c + 409 * v + 128) >> 8, 0, 255);
                        int g = std::clamp((298 * c - 100 * u - 208 * v + 128) >> 8, 0, 255);
                        int b = std::clamp((298 * c + 516 * u + 128) >> 8, 0, 255);
                        return 0xFF000000 | (b << 16) | (g << 8) | r;
                        };

                    out[y * width + x] = yuvToRGBA(y0);
                    if (x + 1 < width) out[y * width + x + 1] = yuvToRGBA(y1);
                }
            }
            return out;
        }

        // 일반 비압축 텍스처 (Twiddled 또는 Rectangular/Stride)
        uint32_t rowStride = (!isTwiddled && strideWidth > 0) ? strideWidth : width;

        for (uint32_t y = 0; y < height; ++y) {
            for (uint32_t x = 0; x < width; ++x) {
                uint32_t srcIdx = isTwiddled ? GetTwiddledIndex(x, y, width, height) : (y * rowStride + x);
                uint32_t addr = (vramOffset + srcIdx * 2) & vramMask;
                uint16_t texel = *reinterpret_cast<const uint16_t*>(&vram[addr]);

                out[y * width + x] = ConvertTexel16ToRGBA8888(texel, pixelFormat);
            }
        }
        return out;
    }
};