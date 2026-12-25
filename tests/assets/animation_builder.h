// Builds animations of materials in the game's format, for tests.
#pragma once

#include <bit>
#include <string>
#include <vector>

#include "image_builder.h"

// A frame of a curve. Smooth curves also have how steep they are on both sides of it.
struct MadeFrame {
    int frame;
    float value;
    float before = 0;
    float after = 0;
};

struct MadeCurve {
    int kind = 1;                  // 1 straight, 2 smooth, 3 jumps
    std::vector<MadeFrame> frames; // none for a number that stays
};

struct MadeChange {
    // 1 translation, 2 texture, 3 diffuse, 4 constant, 5 rotation, 6 scale, 7 ambient, 8 and 9 highlights, 10 emission
    int kind;
    int material;
    int number; // left out for the kinds that have none: 3, 7, 8, 9 and 10
    std::vector<MadeCurve> curves;
};

struct AnimationBuilder {
    int frameCount = 60;
    bool repeats = true;
    std::vector<MadeChange> changes;

    std::string Build() const {
        constexpr std::size_t kStart = 0x20;
        constexpr std::size_t kList = kStart + 0x14;
        Bytes file;
        file.PutText(0, "cmab");
        file.Put32(0x04, 1);
        file.Put32(0x10, 1);
        file.Put32(0x14, kStart);
        file.Put32(0x1C, 0);
        file.Put32(kStart, 0xFFFFFFFF);
        file.Put32(kStart + 0x04, frameCount);
        file.Put32(kStart + 0x08, repeats);
        file.Put32(kStart + 0x0C, kList - kStart);
        file.Put32(kStart + 0x10, 0);
        file.PutText(kList, "mads");
        file.Put32(kList + 4, changes.size());
        file.data.resize(kList + 8 + 4 * changes.size());
        for (std::size_t i = 0; i < changes.size(); i++) {
            file.Put32(kList + 8 + 4 * i, file.Size() - kList);
            AddChange(file, changes[i]);
        }
        file.Put32(0x18, file.Size());
        file.PutText(file.Size(), "strt");
        file.Put32(file.Size(), 0);
        file.Put32(0x08, file.Size());
        return file.data;
    }

  private:
    static void AddChange(Bytes& file, const MadeChange& change) {
        const std::size_t start = file.Size();
        file.PutText(start, "mmad");
        file.Put32(start + 4, change.kind);
        file.Put32(start + 8, change.material);
        const bool hasNumber = change.kind != 3 && change.kind < 7;
        if (hasNumber) {
            file.Put32(start + 12, change.number);
        }
        const std::size_t offsets = file.Size();
        file.data.resize(offsets + 2 * change.curves.size());
        file.Align(4);
        for (std::size_t i = 0; i < change.curves.size(); i++) {
            const MadeCurve& curve = change.curves[i];
            if (curve.frames.empty()) {
                continue;
            }
            const std::size_t at = file.Size();
            file.Put16(offsets + 2 * i, static_cast<unsigned>(at - start));
            file.Put16(at, curve.kind);
            file.Put16(at + 2, static_cast<unsigned>(curve.frames.size()));
            file.Put16(at + 4, curve.frames.front().frame & 0xFFFF);
            file.Put16(at + 6, curve.frames.back().frame & 0xFFFF);
            file.Put32(at + 8, std::bit_cast<unsigned>(1.f));
            file.Put32(at + 12, 0);
            for (const MadeFrame& frame : curve.frames) {
                file.Put32(file.Size(), static_cast<unsigned>(frame.frame));
                file.Put32(file.Size(), std::bit_cast<unsigned>(frame.value));
                if (curve.kind == 2) {
                    file.Put32(file.Size(), std::bit_cast<unsigned>(frame.before));
                    file.Put32(file.Size(), std::bit_cast<unsigned>(frame.after));
                }
            }
        }
    }
};
