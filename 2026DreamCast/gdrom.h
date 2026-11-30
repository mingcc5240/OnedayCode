#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <cstring>

struct GDTrack {
    int number = 0;
    std::string filepath;
    bool isData = true;
    uint32_t sectorSize = 2352;
    uint32_t startFAD = 150;
    uint32_t sectorCount = 0;
    uint32_t fileOffset = 0;
};

class GDROM {
public:
    bool discLoaded = false;
    std::vector<GDTrack> tracks;
    uint32_t leadOutFAD = 549300; // GD-ROM 고밀도 영역 표준 Lead-out

    bool LoadCUE(const std::string& cuePath) {
        tracks.clear();
        discLoaded = false;

        std::ifstream file(cuePath);
        if (!file.is_open()) return false;

        std::filesystem::path baseDir = std::filesystem::path(cuePath).parent_path();
        std::string currentBin;
        std::string line;
        GDTrack cur = {};
        bool inTrack = false;

        while (std::getline(file, line)) {
            std::istringstream iss(line);
            std::string cmd;
            iss >> cmd;

            if (cmd == "FILE") {
                size_t q1 = line.find('"');
                size_t q2 = line.rfind('"');
                if (q1 != std::string::npos && q2 != std::string::npos && q2 > q1) {
                    currentBin = (baseDir / line.substr(q1 + 1, q2 - q1 - 1)).string();
                }
            } else if (cmd == "TRACK") {
                if (inTrack) tracks.push_back(cur);
                cur = {};
                std::string type;
                iss >> cur.number >> type;
                cur.filepath = currentBin;
                cur.isData = (type.find("MODE") != std::string::npos);
                cur.sectorSize = (type.find("2048") != std::string::npos) ? 2048 : 2352;
                inTrack = true;
            } else if (cmd == "INDEX" && inTrack) {
                int idx = 0;
                std::string msf;
                iss >> idx >> msf;
                if (idx == 1) {
                    int m = 0, s = 0, f = 0;
                    if (sscanf_s(msf.c_str(), "%d:%d:%d", &m, &s, &f) == 3) {
                        uint32_t lba = (m * 60 + s) * 75 + f;
                        cur.fileOffset = lba * cur.sectorSize;
                    }
                }
            }
        }
        if (inTrack) tracks.push_back(cur);
        if (tracks.empty()) return false;

        // 각 트랙의 섹터 수 및 GD-ROM FAD(Frame Address) 계산
        uint32_t curFAD = 150;
        for (size_t i = 0; i < tracks.size(); ++i) {
            if (tracks[i].number == 3) {
                curFAD = 45150; // GD-ROM 고밀도 영역(Session 2) 시작 FAD 고정
            }
            tracks[i].startFAD = curFAD;

            std::error_code ec;
            uint64_t fsize = std::filesystem::file_size(tracks[i].filepath, ec);
            if (!ec && fsize > tracks[i].fileOffset) {
                // 같은 .bin 파일을 다음 트랙과 공유하는 경우 처리
                if (i + 1 < tracks.size() && tracks[i + 1].filepath == tracks[i].filepath) {
                    tracks[i].sectorCount = (tracks[i + 1].fileOffset - tracks[i].fileOffset) / tracks[i].sectorSize;
                } else {
                    tracks[i].sectorCount = static_cast<uint32_t>((fsize - tracks[i].fileOffset) / tracks[i].sectorSize);
                }
            }
            curFAD += tracks[i].sectorCount;
        }

        if (curFAD > 45150) leadOutFAD = curFAD;
        discLoaded = true;
        return true;
    }

    // 408바이트 GD-ROM TOC 생성 (area: 0=저밀도, 1=고밀도)
    void BuildTOC(uint8_t* out408, bool highDensity) const {
        std::memset(out408, 0xFF, 408);
        

        auto writeEntry = [&](int idx, uint8_t ctrlAdr, uint32_t val24) {
            out408[idx * 4 + 0] = ctrlAdr;
            out408[idx * 4 + 1] = (val24 >> 16) & 0xFF;
            out408[idx * 4 + 2] = (val24 >> 8) & 0xFF;
            out408[idx * 4 + 3] = val24 & 0xFF;
            };

        int firstTrack = 99, lastTrack = 0;
        for (const auto& t : tracks) {
            if (highDensity && t.number < 3) continue;
            if (!highDensity && t.number >= 3) continue;

            uint8_t ctrlAdr = t.isData ? 0x41 : 0x01; // 0x41: Data, 0x01: Audio
            writeEntry(t.number - 1, ctrlAdr, t.startFAD);
            if (t.number < firstTrack) firstTrack = t.number;
            if (t.number > lastTrack)  lastTrack = t.number;
        }

        if (firstTrack <= lastTrack) {
            writeEntry(99,  0x41, static_cast<uint32_t>(firstTrack) << 16);
            writeEntry(100, 0x41, static_cast<uint32_t>(lastTrack) << 16);
            writeEntry(101, 0x41, highDensity ? leadOutFAD : 13085);
        }
    }

    // FAD 기준 2048바이트 데이터 섹터 읽기
    bool ReadSector2048(uint32_t fad, uint8_t* dst) const {
        std::memset(dst, 0, 2048);
        for (const auto& t : tracks) {
            if (fad >= t.startFAD && fad < t.startFAD + t.sectorCount) {
                uint32_t relSector = fad - t.startFAD;
                uint64_t pos = static_cast<uint64_t>(t.fileOffset) + static_cast<uint64_t>(relSector) * t.sectorSize;
                if (t.sectorSize == 2352 && t.isData) {
                    pos += 16; // Sync(12) + Header(4) 건너뛰기
                }
                std::ifstream f(t.filepath, std::ios::binary);
                if (!f.is_open()) return false;
                f.seekg(static_cast<std::streamoff>(pos), std::ios::beg);
                return static_cast<bool>(f.read(reinterpret_cast<char*>(dst), 2048));
            }
        }
        return false;
    }
};