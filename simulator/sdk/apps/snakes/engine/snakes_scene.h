#pragma once
#include "snakes_engine.h"
#include "snakes_renderer.h"

namespace snakes {
class Scene {
    Sprite floor;
    Sprite under;
    Sprite logo;
    Sprite scoreDigits;
    Sprite clock;
    Sprite boostBar;
    Sprite barEmpty;
    Sprite barFull;
    Sprite health;
    Sprite healthOutline;
    Sprite lifeIcon;
    Sprite lifeDigits;
    Mesh pickup;
    Mesh letters[11];
    Mesh life;
    Mesh playerHead;
    Mesh playerTail;
    Mesh deathEffect;
    Vec3 playerProfile[5]{};
    float yaw = 0;
    bool cameraSet = false;
    std::vector<Vec3> points;
    std::vector<uint32_t> floorColors;
    Bytes headEdges;
    Bytes tailEdges;
    Bytes bodyEdges;

    struct VisibleCell {
        Cell cell;
        Vec3 center;
        float ahead;
        uint64_t flags;
    };

    std::vector<VisibleCell> visible;

  public:
    Rasterizer raster;
    uint32_t rendered = 0;
    uint32_t floorUs = 0;
    uint32_t objectsUs = 0;
    uint32_t bodyUs = 0;
    uint32_t clearUs = 0;
    uint32_t gridUs = 0;
    uint32_t planeUs = 0;

    static uint32_t clockUs() {
#ifdef ARDUINO
        return micros();
#else
        return 0;
#endif
    }

    void load(const Pack& pack, const Engine& game) {
        floor.open(pack.get(("sprite/" + game.levelName).c_str()));
        under.open(pack.get(("sprite/" + game.levelName + "_u").c_str()));
        logo.open(pack.get("sprite/mainlogo"));
        scoreDigits.open(pack.get("sprite/bigFatNumbers"));
        clock.open(pack.get("sprite/clock"));
        boostBar.open(pack.get("sprite/Boost"));
        barEmpty.open(pack.get("sprite/evolver_bar-empty"));
        barFull.open(pack.get("sprite/evolver_bar-full"));
        health.open(pack.get("sprite/health_normal"));
        healthOutline.open(pack.get("sprite/Health_Bold"));
        lifeIcon.open(pack.get("sprite/life"));
        lifeDigits.open(pack.get("sprite/fatNumbers"));
        playerHead.open(pack.get("mesh/player-head"));
        playerTail.open(pack.get("mesh/player-tail"));
        deathEffect.open(pack.get("mesh/snake_death_effect"));
        headEdges = pack.get("edges/player-head");
        tailEdges = pack.get("edges/player-tail");
        bodyEdges = pack.get("edges/player-body");
        auto profile = pack.get("profile/player-body");
        if (profile.byteCount == 60) {
            for (int profileIndex = 0; profileIndex < 5; profileIndex = profileIndex + 1) {
                playerProfile[profileIndex] = {readFloat32(profile.bytes + profileIndex * 12),
                                               readFloat32(profile.bytes + profileIndex * 12 + 4),
                                               readFloat32(profile.bytes + profileIndex * 12 + 8)};
            }
        }
        pickup.open(pack.get("mesh/pickup"));
        life.open(pack.get("mesh/1up"));
        const char* names[] = {"S", "N", "A", "K", "E", "S", "N", "O", "K", "I", "A"};
        for (int letterIndex = 0; letterIndex < 11; letterIndex = letterIndex + 1) {
            letters[letterIndex].open(
                pack.get((std::string("mesh/letter_") + names[letterIndex]).c_str()));
        }
        cameraSet = false;
    }

    void draw(Engine& game, uint16_t* pixels, uint16_t* depth, float frameDeltaSeconds,
              int cameraMode = 0) {
        uint32_t start = clockUs();
        if (game.body.empty()) {
            raster.begin(pixels, depth);
            return;
        }
        raster.begin(pixels, depth, 240, 320, false, false);
        clearUs = clockUs() - start;
        float targetYaw = atan2f(game.direction(game.heading).coordinateX,
                                 -game.direction(game.heading).coordinateZ);
        if (!cameraSet) {
            yaw = targetYaw;
            cameraSet = true;
        }
        float yawDelta = targetYaw - yaw;
        while (yawDelta > 3.141592654f) {
            yawDelta = yawDelta - 6.283185307f;
        }
        while (yawDelta < -3.141592654f) {
            yawDelta = yawDelta + 6.283185307f;
        }
        yaw = yaw + (yawDelta * (1.f - expf(-frameDeltaSeconds * 12.f)));
        Vec3 direction{sinf(yaw), 0, -cosf(yaw)};
        Vec3 head = game.head();
        float distance = 5.5f;
        float height = 4.f;
        if (cameraMode) {
            distance = 8.f;
            height = 6.f;
        }
        // Native player origin is above layer-one floor by one world unit; our
        // horizontal unit is a full cell (two native world units).
        auto cameraHead = head + Vec3{0, .5f, 0};
        raster.camera(cameraHead - direction * distance + Vec3{0, height, 0},
                      cameraHead + direction * 5.5f);
        const auto& level = game.level;
        Cell origin = game.body.front();
        const Sprite* texture = &floor;
        if (origin.coordinateY == 0 && under.data) {
            texture = &under;
        }
        // Draw repeated cells around the head, not a moving/scaled bitmap. Every
        // triangle is clipped against the near plane and depth tested.
        floorColors.assign(41 * 41, 0);
        visible.clear();
        for (int rowOffset = -20; rowOffset <= 20; rowOffset = rowOffset + 1) {
            for (int columnOffset = -20; columnOffset <= 20; columnOffset = columnOffset + 1) {
                Cell cell{
                    uint8_t(Engine::wrap(int(origin.coordinateX) + columnOffset, level.width)),
                    origin.coordinateY,
                    uint8_t(Engine::wrap(int(origin.coordinateZ) + rowOffset, level.depth))};
                const int worldRow = int(origin.coordinateZ) + rowOffset;
                Vec3 center{float(origin.coordinateX + columnOffset) +
                                gridColumnOffset(level.hexagonal, worldRow),
                            0, float(worldRow) * gridRowHeight(level.hexagonal)};
                Vec3 relativePosition = center - head;
                float ahead = dot(relativePosition, direction);
                float side = relativePosition.coordinateX * direction.coordinateZ -
                             relativePosition.coordinateZ * direction.coordinateX;
                if (ahead < -6 || fabsf(side) > (ahead + 7) * .85f + 2) {
                    continue;
                }
                uint64_t flags = game.flags(cell);
                uint16_t color;
                if (texture->data) {
                    color =
                        texture->color(cell.coordinateX % texture->width,
                                       texture->height - 1 - (cell.coordinateZ % texture->height));
                } else {
                    color = 0x03e0;
                }
                color =
                    Rasterizer::shade(color, std::min(.5f, std::max(0.f, (27.f - ahead) / 20.f)));
                // DAT group 7 maps to world bit 0x400000, explicitly skipped by the
                // original floor renderer at 0x374fc. Group 4 is a power-path tile.
                if (!(flags & (1ull << 7))) {
                    floorColors[(rowOffset + 20) * 41 + columnOffset + 20] = 0x10000 | color;
                }
                if ((flags & 3) ||
                    (ahead < 18 && (flags & (((1ull << 36) - 1) & ~((1ull << 15) - 1))) &&
                     game.available(cell))) {
                    visible.push_back({cell, center, ahead, flags});
                }
            }
        }
        gridUs = clockUs() - start - clearUs;
        uint32_t planeStart = clockUs();
        raster.floorPlane(floorColors.data(), origin.coordinateX, origin.coordinateZ, 20,
                          level.hexagonal);
        planeUs = clockUs() - planeStart;
        floorUs = clockUs() - start;
        start = clockUs();
        for (auto& item : visible) {
            Cell cell = item.cell;
            Vec3 center = item.center;
            float ahead = item.ahead;
            uint64_t flags = item.flags;
            if (flags & 3) {
                float wallHeight = .45f;
                uint16_t wallColor = 0x6186;
                if (flags & 2) {
                    wallHeight = .8f;
                    wallColor = 0x39e7;
                }
                raster.box(center, .4f, wallHeight, wallColor);
            }
            if (ahead < 18 && game.available(cell)) {
                if (flags & (1ull << 15)) {
                    int type = game.pickupType(cell);
                    uint16_t color;
                    if (type == 2 || type == 3) {
                        color = 0xf800;
                    } else if (type == 5) {
                        color = 0xffff;
                    } else {
                        color = 0x07e0;
                    }
                    raster.model(pickup, center + Vec3{0, .4f, 0}, game.elapsed * .002f, color,
                                 int(game.elapsed / 70), .5f);
                }
                for (int letterBit = 24; letterBit <= 34; letterBit = letterBit + 1) {
                    if (flags & (1ull << letterBit)) {
                        raster.model(letters[letterBit - 24], center + Vec3{0, .65f, 0},
                                     game.elapsed * .001f, 0xffe0, int(game.elapsed / 70), .55f);
                    }
                }
                if (flags & (1ull << 35)) {
                    raster.model(life, center + Vec3{0, .4f, 0}, game.elapsed * .002f, 0xf800,
                                 int(game.elapsed / 70), .5f);
                }
            }
        }
        objectsUs = clockUs() - start;
        start = clockUs();
        // Material rings are sampled at fixed distances behind the moving head.
        // They travel along the entire path even between cell boundaries. No ring
        // is anchored to a board cell or regenerated by the frame rate.
        // Native 0x3fafc skips odd quarter-history indices. Geometry therefore
        // joins every TWO quarter-segments, not every history entry.
        float visibleLength = game.visibleLengthQuarters();
        int sectionCount = std::max(1, int(ceilf(visibleLength * .5f)));
        points.resize(sectionCount + 1);
        // Unwrap and measure the trail once. The old per-ring sampling traversed
        // it five times, repeating thousands of square roots per frame.
        Vec3 trail[Engine::BodyLimit + 1];
        float trailDistance[Engine::BodyLimit + 1]{};
        int count = 1;
        trail[0] = game.head();
        const float worldWidth = level.width;
        const float worldDepth = level.depth * gridRowHeight(level.hexagonal);
        for (auto cell : game.body) {
            if (count > Engine::BodyLimit) {
                break;
            }
            auto position = level.point(cell);
            position.coordinateY = 0;
            auto previousPosition = trail[count - 1];
            while (position.coordinateX - previousPosition.coordinateX > worldWidth * .5f) {
                position.coordinateX = position.coordinateX - worldWidth;
            }
            while (position.coordinateX - previousPosition.coordinateX < -worldWidth * .5f) {
                position.coordinateX = position.coordinateX + worldWidth;
            }
            while (position.coordinateZ - previousPosition.coordinateZ > worldDepth * .5f) {
                position.coordinateZ = position.coordinateZ - worldDepth;
            }
            while (position.coordinateZ - previousPosition.coordinateZ < -worldDepth * .5f) {
                position.coordinateZ = position.coordinateZ + worldDepth;
            }
            float length = sqrtf(dot(position - previousPosition, position - previousPosition));
            if (length < 1e-6f) {
                continue;
            }
            trail[count] = position;
            trailDistance[count] = trailDistance[count - 1] + length;
            count = count + 1;
        }
        auto sample = [&](float distance) {
            for (int pointIndex = 1; pointIndex < count; pointIndex = pointIndex + 1) {
                if (distance <= trailDistance[pointIndex]) {
                    return trail[pointIndex - 1] +
                           (trail[pointIndex] - trail[pointIndex - 1]) *
                               ((distance - trailDistance[pointIndex - 1]) /
                                (trailDistance[pointIndex] - trailDistance[pointIndex - 1]));
                }
            }
            return trail[count - 1];
        };
        Vec3 tangent[33];
        for (int pointIndex = 0; pointIndex <= sectionCount; pointIndex = pointIndex + 1) {
            float distance = std::min(float(pointIndex * 2), visibleLength) * .25f;
            points[pointIndex] = sample(distance) + Vec3{0, .5f, 0};
            tangent[pointIndex] =
                unit(sample(std::max(0.f, distance - .08f)) - sample(distance + .08f));
        }
        if (game.snakeVisible()) {
            for (int sectionIndex = 0; sectionIndex < sectionCount;
                 sectionIndex = sectionIndex + 1) {
                Vec3 sectionStart = points[sectionIndex];
                Vec3 sectionEnd = points[sectionIndex + 1];
                if (dot(sectionStart - sectionEnd, sectionStart - sectionEnd) < .000001f ||
                    !raster.visible((sectionStart + sectionEnd) * .5f, .65f)) {
                    continue;
                }
                raster.playerSection(sectionStart, sectionEnd, tangent[sectionIndex],
                                     tangent[sectionIndex + 1], playerProfile, 0xf000, bodyEdges);
            }
            raster.playerModel(playerHead, points.front(), game.direction(game.heading), 0xf000,
                               headEdges);
            if (sectionCount > 0) {
                raster.playerModel(playerTail, points.back(),
                                   unit(points[sectionCount - 1] - points[sectionCount]), 0xf000,
                                   tailEdges);
            }
        } else if (game.deathEffectVisible()) {
            // Native effect 16 (0x27474..0x274a4), emitted after contraction at
            // 0x43b9c. It is a camera-facing 25-frame mesh, not a guessed explosion.
            // The color ramp is from 0x3461c..0x346b4. Timing still uses our 20 Hz.
            int frame = game.deathFrame;
            int effectColor = 0xfff;
            if (frame >= 6 && frame < 14) {
                int colorStep = 15 - (frame - 6);
                effectColor = (colorStep << 8) | (colorStep << 4) | 15;
            } else if (frame >= 14 && frame < 16) {
                int colorStep = (frame - 14) * 4;
                effectColor =
                    ((colorStep - 8) * 256) | ((8 - colorStep) * 16) | (15 - colorStep * 2);
            } else if (frame >= 16) {
                effectColor = (15 - (frame - 16) * 2) * 256;
            }
            raster.billboard(deathEffect, points.front(),
                             Rasterizer::rgb(((effectColor >> 8) & 15) * 16,
                                             ((effectColor >> 4) & 15) * 16,
                                             (effectColor & 15) * 16),
                             frame, .5f);
        }
        bodyUs = clockUs() - start;
        // Original HUD sprite pixels, with no resampling or screenshot crops.
        uint32_t score = game.score;
        char digits[7];
        snprintf(digits, sizeof(digits), "%06lu", (unsigned long)(score % 1000000));
        for (int digitIndex = 0; digitIndex < 6; digitIndex = digitIndex + 1) {
            raster.sprite(scoreDigits, 74 + digitIndex * 16, 0, digits[digitIndex] - '0');
        }
        raster.sprite(barEmpty, 74, 17);
        if (barFull.data) {
            int barWidth =
                std::max(0, int(barFull.width) - int(barFull.width) * game.progress /
                                                     std::max(10, int(level.settings[7])));
            for (int row = 0; row < std::min(int(barFull.height), 303); row = row + 1) {
                for (int column = 0; column < std::min(barWidth, 166); column = column + 1) {
                    if (barFull.alpha(column, row)) {
                        pixels[(17 + row) * 240 + 74 + column] = barFull.color(column, row);
                    }
                }
            }
        }
        raster.sprite(clock, 3, 294, game.elapsed / 1000 % std::max(1, int(clock.frames)));
        if (fabsf(game.speed - game.baseSpeed()) > .05f && game.phase == Engine::Playing) {
            raster.sprite(boostBar, 189, 297,
                          std::max(0, int(boostBar.frames) - 1) * (100 - game.boost) / 100);
        } else {
            raster.sprite(healthOutline, 189, 297);
            raster.sprite(health, 191, 299, std::min(64, std::max(0, game.lengthQuarters)));
        }
        // Original life/number assets, not screenshot cutouts. Keep a readable
        // counter throughout play; the transient head fades out on loss and moves
        // into the counter on gain. Placement/cadence are still port UI, not proof
        // of exact native HUD animation timing.
        raster.sprite(lifeIcon, 1, 30);
        int unitsPosition = 58;
        if (game.lives >= 10) {
            raster.sprite(lifeDigits, 58, 34, game.lives / 10);
            unitsPosition = 68;
        }
        raster.sprite(lifeDigits, unitsPosition, 34, game.lives % 10);
        uint32_t lifeAge = game.elapsed - game.lifeChangedAt;
        if (game.lifeChange && lifeAge < Engine::LifeAnimationMs) {
            float animationProgress = float(lifeAge) / Engine::LifeAnimationMs;
            int iconY;
            uint8_t alpha;
            if (game.lifeChange > 0) {
                iconY = 30 + int((1.f - animationProgress) * 28);
                alpha = uint8_t(animationProgress * 220);
            } else {
                iconY = 30 + int(animationProgress * 28);
                alpha = uint8_t((1.f - animationProgress) * 220);
            }
            raster.sprite(lifeIcon, 1, iconY, 0, alpha);
        }
        rendered = rendered + 1;
    }

    void tutorial(const Pack& pack, const Level& level, const std::string& name, uint16_t* pixels,
                  uint16_t* depth, uint32_t time) {
        raster.begin(pixels, depth, 240, 320, false);
        raster.projection(140, 208);
        Vec3 center{(level.width - 1) * .5f, 0, (level.depth - 1) * .5f};
        float cameraAngle = time * .00018f;
        raster.camera(center + Vec3{cosf(cameraAngle) * 10, 10, sinf(cameraAngle) * 10}, center);
        Sprite texture;
        texture.open(pack.get(("sprite/" + name).c_str()));
        for (int row = 0; row < level.depth; row = row + 1) {
            for (int column = 0; column < level.width; column = column + 1) {
                Vec3 position{float(column), 0, float(row)};
                uint16_t tileColor;
                if (texture.data) {
                    tileColor = texture.color(column % texture.width,
                                              texture.height - 1 - (row % texture.height));
                } else {
                    tileColor = 0x03e0;
                }
                raster.tile(position, level.hexagonal, tileColor);
            }
        }
        for (auto cell : level.groups[15]) {
            Vec3 position = level.point(cell);
            position.coordinateY = .25f;
            raster.model(pickup, position, time * .001f, 0x07e0, int(time / 70), .6f);
        }
    }
};
} // namespace snakes
