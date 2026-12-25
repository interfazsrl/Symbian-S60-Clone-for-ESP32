#pragma once
#include <algorithm>
#include <cstdint>

namespace snakes {
// ARM 0x51574 / 0x51928: four updates expand/collapse the rows vertically.
// 0x50c68 / 0x6bc18: selection flash falls by 1/8; pulse moves by 1/16
// between 1/2 and 1. Wall-clock period is provisional, not recovered timing.
// Interpolate between native states so rendering cadence cannot change speed.
struct MenuMotion {
    static constexpr uint32_t StepMs = 50;
    static constexpr uint32_t TravelMs = 4 * StepMs;

    struct Layout {
        int count;
        int selected;
        float scale;
        bool outgoing;
        bool text;
    };

    uint32_t began = 0;
    uint32_t flashAt[6]{};
    uint32_t selectedAt = 0;
    int count = 0;
    int selected = 0;
    int outgoingCount = 0;
    int outgoingSelected = 0;

    static uint32_t age(uint32_t now, uint32_t start) {
        if (int32_t(now - start) > 0) {
            return now - start;
        }
        return 0;
    }

    void enter(uint32_t now, int itemCount, int oldCount = 0, int oldSelection = 0) {
        began = now;
        count = itemCount;
        selected = 0;
        outgoingCount = oldCount;
        outgoingSelected = oldSelection;
        selectedAt = now;
        if (oldCount) {
            selectedAt = now + TravelMs;
        }
        for (auto& flashTime : flashAt) {
            flashTime = selectedAt;
        }
    }

    Layout layout(uint32_t now) const {
        uint32_t elapsedMs = age(now, began);
        if (outgoingCount && elapsedMs < TravelMs) {
            return {outgoingCount, outgoingSelected, 1.f - float(elapsedMs) / TravelMs, true,
                    false};
        }
        if (outgoingCount) {
            elapsedMs = elapsedMs - TravelMs;
        }
        return {count, selected, std::min(1.f, float(elapsedMs) / TravelMs), false,
                elapsedMs >= TravelMs};
    }

    void settle(uint32_t now) {
        began = now - TravelMs;
        outgoingCount = 0;
    }

    void select(int index, uint32_t now) {
        selected = index;
        selectedAt = now;
        flashAt[index] = now;
    }

    float flash(int index, uint32_t now) const {
        return std::max(0.f, 1.f - float(age(now, flashAt[index])) / (8 * StepMs));
    }

    float pulse(uint32_t now) const {
        uint32_t elapsedMs = age(now, selectedAt);
        if (elapsedMs <= StepMs) {
            return .5f;
        }
        elapsedMs = elapsedMs - StepMs;
        auto pulseAtStep = [](unsigned step) {
            step = step % 18;
            if (step <= 8) {
                return .5f + step / 16.f;
            }
            if (step == 9) {
                return 1.f;
            }
            return 1.f - (step - 9) / 16.f;
        };
        unsigned step = elapsedMs / StepMs;
        float stepFraction = float(elapsedMs % StepMs) / StepMs;
        return pulseAtStep(step) * (1 - stepFraction) + pulseAtStep(step + 1) * stepFraction;
    }

    static int top(int itemCount) {
        return 162 - itemCount * 12;
    }

    static int rowY(const Layout& rowLayout, int rowIndex) {
        return int(160 + (top(rowLayout.count) + rowIndex * 24 - 160) * rowLayout.scale);
    }

    static int height(const Layout& rowLayout) {
        return std::max(4, int(20 * rowLayout.scale));
    }

    int hit(int touchX, int touchY, uint32_t now) const {
        auto currentLayout = layout(now);
        if (!currentLayout.text || touchX < 0 || touchX >= 240 || touchY < top(count)) {
            return -1;
        }
        int row = (touchY - top(count)) / 24;
        if (row < count && (touchY - top(count)) % 24 <= 20) {
            return row;
        }
        return -1;
    }
};
} // namespace snakes
