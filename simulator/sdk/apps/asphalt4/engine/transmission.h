#pragma once
// Recovered transmission update (original Thumb entry 0x23cc8).
// This is one subsystem, not the complete handling/collision simulation.
#include <stdint.h>

namespace asphalt4 {
struct Transmission {
    int32_t gear = 1;
    int32_t topGear = 5;
    int32_t shiftTicks = 0;
    int32_t shiftDuration = 0;
    int32_t progress = 0;
    int32_t nitroLevel = 0;
    int32_t accelerating = 0;
    int32_t speed = 0;
    uint32_t flags = 0;
    int32_t duration[8]{};
    int32_t brakeRamp = 0;
    int32_t brakeTicks = 0;
    int32_t brakeForce = 0;

    bool valid() const {
        return topGear >= 1 && topGear < 8 && gear >= 1 && gear <= topGear && nitroLevel >= 0 &&
               nitroLevel < 3;
    }

    // Original 0x238da, applied before advance in 0x257c8.
    void brake(uint32_t input) {
        if (input & 8) {
            brakeTicks = brakeTicks + 1;
            if (brakeRamp < 16 || (brakeTicks > 9 && brakeRamp < 48)) {
                brakeRamp = brakeRamp + 2;
            }
            progress = progress - ((brakeRamp * brakeForce) / 16);
            accelerating = -1;
        } else {
            if (brakeRamp > 16) {
                brakeRamp = brakeRamp - 8;
            }
            if (brakeRamp < 5) {
                brakeRamp = 0;
                brakeTicks = 0;
            } else {
                brakeRamp = brakeRamp - 4;
            }
        }
        if (input & 16) {
            progress = progress - (brakeForce / 2);
            accelerating = -1;
        }
    }

    void advance(uint32_t input) {
        // The caller performs braking/coasting and decrements the shift timer.
        // Keeping that separate matches the ordering of the native car update.
        if (!valid()) {
            return;
        }
        uint32_t oldFlags = flags;
        if (shiftTicks == 0 && (input & 4)) {
            int previousGear = gear;
            if (flags & 4) {
                int gearMultiplier;
                int gearBonus;
                if (gear == topGear) {
                    gearMultiplier = 2;
                    gearBonus = 8;
                } else {
                    gearMultiplier = 4;
                    gearBonus = 16;
                }
                progress = progress + ((nitroLevel + 1) * gearMultiplier + gearBonus);
            } else {
                int gearBonus;
                if (gear == topGear) {
                    gearBonus = 8;
                } else {
                    gearBonus = 16;
                }
                progress = progress + gearBonus;
            }
            accelerating = 1;
            if (gear < topGear && !(flags & 16)) {
                if (duration[gear] < progress) {
                    progress = 0;
                    gear = previousGear + 1;
                    accelerating = 0;
                    shiftTicks = shiftDuration;
                }
            } else if (duration[gear] <= progress) {
                progress = duration[gear];
            }
        }
        if (accelerating == 1) {
            flags = oldFlags | 0x200;
        } else {
            flags = oldFlags & ~0x200u;
        }
        if (progress < 0) {
            if (gear < 2) {
                progress = 0;
            } else {
                gear = gear - 1;
                shiftTicks = 0;
                progress = duration[gear];
            }
        }
        if (duration[gear] < progress) {
            gear = gear + 1;
            if (gear >= topGear) {
                gear = topGear;
                shiftTicks = 0;
                progress = duration[gear];
                return;
            }
            progress = 0;
        } else if (progress < 0) {
            gear = gear - 1;
            if (gear < 1) {
                gear = 1;
                shiftTicks = 0;
                speed = 0;
                progress = 0;
                return;
            }
            progress = duration[gear];
        }
    }
};
} // namespace asphalt4
