#pragma once
#include <cstdint>
#include <vector>
#include <cstring>

struct TAVertex {
    float x, y, z;
    float u, v;
    float r, g, b, a;
};

// TA.h 의 TextureInfo 구조체를 아래로 교체하세요:
struct TextureInfo {
    bool enabled = false;
    uint32_t vramOffset = 0;
    uint32_t width = 64;
    uint32_t height = 64;
    uint32_t strideWidth = 0;
    uint8_t format = 0;
    bool twiddled = true;
    bool isVQ = false;

    bool operator==(const TextureInfo& o) const {
        return enabled == o.enabled && vramOffset == o.vramOffset &&
               width == o.width && height == o.height &&
               strideWidth == o.strideWidth && format == o.format &&
               twiddled == o.twiddled && isVQ == o.isVQ;
    }
};

struct TADrawBatch {
    uint8_t listType = 0; // 0: Opaque, 2: Translucent, 4: Punch-Through
    TextureInfo tex;
    std::vector<TAVertex> vertices;
};

class TileAccelerator {
public:


    std::vector<TADrawBatch> batches;
    std::vector<TADrawBatch> renderBatches; // 완성된 프레임 스냅샷
    bool renderTriggered = false;

    void Reset() {
        fifoIndex = 0;
        stripCount = 0;
        batches.clear();
        renderBatches.clear();
        currentTex = {};
        renderTriggered = false;
    }
   
    

    // 반환값: SB_ISTNRM에 OR할 인터럽트 비트 (0이면 없음)
    uint32_t WriteFIFO32(uint32_t data) {
        fifoBuffer[fifoIndex++] = data;
        if (fifoIndex == 8) {
            uint32_t irqBit = ProcessPacket();
            fifoIndex = 0;
            return irqBit;
        }
        return 0;
    }

 
   
 
    void StartRender() {
        size_t totalVerts = 0;
        for (const auto& b : batches) totalVerts += b.vertices.size();

        if (totalVerts > 0) {
            renderBatches = batches;
            renderTriggered = true;
        }
    }

    void ClearFrame() {
        batches.clear(); // 다음 프레임 수집용만 비움 (renderBatches는 유지)
        stripCount = 0;
        renderTriggered = false;
    }
  
    

private:
    uint8_t currentListType = 0;
    uint32_t fifoBuffer[8] = {};
    int fifoIndex = 0;
    int stripCount = 0;
    TAVertex stripHistory[2] = {};
    TextureInfo currentTex;

    uint32_t ProcessPacket() {
        uint32_t header = fifoBuffer[0];
        uint8_t paraType = (header >> 29) & 0x7;

        switch (paraType) {
        case 0: // End of List -> Holly TA 전송 완료 인터럽트 발생
            stripCount = 0;
            switch (currentListType) {
            case 0: return (1 << 7);  // Opaque
            case 1: return (1 << 8);  // Opaque Modifier
            case 2: return (1 << 9);  // Translucent
            case 3: return (1 << 10); // Translucent Modifier
            case 4: return (1 << 21); // Punch-Through
            default: return (1 << 7);
            }
       //
     case 4: {
         currentListType = (header >> 24) & 0x7;
            stripCount = 0;
            bool hasTexture = (header & (1 << 3)) != 0;
            currentTex.enabled = hasTexture;

            if (hasTexture) {
                uint32_t tsp = fifoBuffer[2];
                uint32_t tcw = fifoBuffer[3];

                uint8_t uSize = (tsp >> 3) & 0x7;
                uint8_t vSize = tsp & 0x7;
                currentTex.width  = 8 << uSize;
                currentTex.height = 8 << vSize;

                currentTex.vramOffset = (tcw & 0x1FFFFF) << 3;
                currentTex.isVQ       = ((tcw >> 30) & 1) != 0;
                currentTex.format     = (tcw >> 27) & 0x7;
                bool isStride         = ((tcw >> 25) & 1) != 0;
                // VQ 텍스처는 항상 Twiddled 구조를 가짐
                currentTex.twiddled   = currentTex.isVQ ? true : (((tcw >> 26) & 1) == 0 && !isStride);
                currentTex.strideWidth = isStride ? currentTex.width : 0;
            }

                // case 4 내부:
            if (batches.empty() || batches.back().listType != currentListType || !(batches.back().tex == currentTex)) {
                TADrawBatch batch;
                batch.listType = currentListType;
                batch.tex = currentTex;
                batches.push_back(batch);
            }
            break;
        }


      //

        case 7: { // Vertex Parameter
            bool endOfStrip = (header & (1 << 28)) != 0;

            TAVertex v = {};
            std::memcpy(&v.x, &fifoBuffer[1], 4);
            std::memcpy(&v.y, &fifoBuffer[2], 4);
            std::memcpy(&v.z, &fifoBuffer[3], 4);

            uint32_t col = 0xFFFFFFFF;
            if (currentTex.enabled) {
                std::memcpy(&v.u, &fifoBuffer[4], 4);
                std::memcpy(&v.v, &fifoBuffer[5], 4);
                col = fifoBuffer[6];
            } else {
                col = fifoBuffer[6];
            }

            if (col == 0) col = 0xFFFFFFFF;
            v.a = ((col >> 24) & 0xFF) / 255.0f;
            v.r = ((col >> 16) & 0xFF) / 255.0f;
            v.g = ((col >> 8)  & 0xFF) / 255.0f;
            v.b = (col & 0xFF) / 255.0f;

            

            // case 7 내부:
            if (batches.empty()) {
                TADrawBatch batch;
                batch.listType = currentListType;
                batch.tex = currentTex;
                batches.push_back(batch);
            }

            if (stripCount >= 2) {
                auto& verts = batches.back().vertices;
                if ((stripCount % 2) == 0) {
                    verts.push_back(stripHistory[0]);
                    verts.push_back(stripHistory[1]);
                    verts.push_back(v);
                } else {
                    verts.push_back(stripHistory[1]);
                    verts.push_back(stripHistory[0]);
                    verts.push_back(v);
                }
            }

            stripHistory[0] = stripHistory[1];
            stripHistory[1] = v;
            stripCount++;

            if (endOfStrip) stripCount = 0;
            break;
        }


        }
        return 0;
    }
};
