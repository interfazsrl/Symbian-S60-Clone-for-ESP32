#pragma once
// Playable reconstruction. Transmission/brake routines are source-verified;
// steering, AI, collision response and timing below are new, not native-equivalent.
#include "render.h"
#include "transmission.h"

namespace asphalt4 {
inline float clamp(float value, float minimum, float maximum) {
    return low(maximum, high(minimum, value));
}

struct Tuning {
    int32_t count = 0;
    int32_t speed[8]{};
    int32_t duration[8]{};

    bool valid() const {
        if (count < 2 || count > 8 || speed[0] != 0) {
            return false;
        }
        for (int gearIndex = 1; gearIndex < count; gearIndex = gearIndex + 1) {
            if (speed[gearIndex] <= speed[gearIndex - 1] || speed[gearIndex] > 600 ||
                duration[gearIndex] < 16 || duration[gearIndex] > 100000) {
                return false;
            }
        }
        return true;
    }
};

enum Phase : int32_t {
    Countdown,
    Running,
    Finished
};

struct Vehicle {
    float distance = 0;
    float lateral = 0;
    float speed = 0;
    float steer = 0;
    float crash = 0;
    float immune = 0;
    float lane = 0;
};

struct RaceState {
    uint32_t ticks = 0;
    uint32_t elapsed = 0;
    uint32_t takedowns = 0;
    uint32_t crashes = 0;
    int32_t phase = Countdown;
    int32_t nitro = 0;
    float countdown = 3;
    float boost = 0;
    float charge = 3;
    float drift = 0;
    float notice = 0;
    Vehicle cars[8]{};
    Transmission transmission;
};

struct Input {
    float steering = 0;
    bool brake = false;
};

// A held key produces repeats, not additional taps. Clock is unsigned/wrap safe.
struct NitroTap {
    uint32_t previous = 0;
    bool armed = false;

    bool press(uint32_t now, bool repeat) {
        if (repeat) {
            return false;
        }
        if (armed && now - previous >= 35 && now - previous <= 420) {
            armed = false;
            return true;
        }
        previous = now;
        armed = true;
        return false;
    }
};

struct Race {
    const Scene* scene = nullptr;
    Tuning tuning;
    float prefix[2001]{};
    float length = 0;
    RaceState raceState;
    // Presentation state stays outside the v1 save ABI. Old race saves still load.
    float yaw = 0;
    float yawRate = 0;
    float roll = 0;
    float pitch = 0;
    float cameraLateral = 0;
    float boostVisual = 0;
    float pickupNotice = 0;
    int driftDirection = 0;
    int lastDirection = 0;
    int shotVictim = -1;
    NitroTap steeringTap;
    float driftVisual = 0;
    float shotTime = 0;
    float shotSide = 1;
    float shotSpeed = 0;
    uint32_t shotCount = 0;
    float driftIdle = 0;
    bool airborne = false;
    float altitude = 0;
    float verticalSpeed = 0;
    float flightTime = 0;
    float landing = 0;
    Vector3 flightPosition{};
    Vector3 flightVelocity{};
    Vector3 flightFront{};
    Vector3 flightSide{};
    uint32_t jumps = 0;
    uint32_t landings = 0;
    Vector3 heading{0, 0, 1};
    float bodySlip = 0;
    float climbed = 0;
    float climbSlope = 0;
    float lastLaunch = -10000;
    float maxLift = 0;
    uint32_t automaticTicks = 0;
    float cameraHeight = 0;
    float cameraHeightVelocity = 0;
    float cameraOffset = 0;
    float cameraOffsetVelocity = 0;
    SmokeParticle smoke[24]{};
    unsigned smokeNext = 0;
    float smokeClock = 0;
    uint32_t cashCollected[3]{};
    uint32_t cash = 0;
    uint32_t cashPickups = 0;
    float cashNotice = 0;
    unsigned lastCash = 0;
    static constexpr float Gravity = 490.5f; // world uses 50 units/metre
    static constexpr float FlightGravity = Gravity * 2.8f;
    static constexpr float ShotDuration = 3.1f;
    float recovery[8]{}; // Transient one-second pit delay; the save ABI stays unchanged.

    void recover(int carIndex) {
        recovery[carIndex] = 1.0f;
        raceState.cars[carIndex].crash = 0;
        raceState.cars[carIndex].speed = 0;
        raceState.cars[carIndex].steer = 0;
        raceState.cars[carIndex].immune = 2.5f;
    }

    uint32_t collected[3]{};
    uint32_t pickups = 0;
    static constexpr int PickupCount = 24;

    bool cinematic() const {
        return shotVictim > 0;
    }

    void resetVisual() {
        memset(recovery, 0, sizeof(recovery));
        driftIdle = 0;
        shotSpeed = 0;
        shotTime = 0;
        driftVisual = 0;
        pickupNotice = 0;
        boostVisual = 0;
        pitch = 0;
        roll = 0;
        yawRate = 0;
        yaw = 0;
        lastDirection = 0;
        driftDirection = 0;
        steeringTap = {};
        shotVictim = -1;
        shotCount = 0;
        cameraLateral = raceState.cars[0].lateral;
        pickups = 0;
        memset(collected, 0, sizeof(collected));
        airborne = false;
        altitude = height(raceState.cars[0].distance);
        landing = 0;
        flightTime = 0;
        verticalSpeed = 0;
        landings = 0;
        jumps = 0;
        cashPickups = 0;
        cash = 0;
        cashNotice = 0;
        memset(cashCollected, 0, sizeof(cashCollected));
        maxLift = 0;
        climbSlope = 0;
        climbed = 0;
        bodySlip = 0;
        lastLaunch = -10000;
        automaticTicks = 0;
        syncHeading();
        cameraHeight = altitude;
        smokeClock = 0;
        cameraOffsetVelocity = 0;
        cameraOffset = 0;
        cameraHeightVelocity = 0;
        smokeNext = 0;
        memset(smoke, 0, sizeof(smoke));
    }

    void syncHeading() {
        Vector3 carPosition;
        Vector3 roadSide;
        roadPose(*scene, section(raceState.cars[0].distance), 0, carPosition, heading, roadSide);
    }

    float headingError() const {
        Vector3 carPosition;
        Vector3 roadForward;
        Vector3 roadSide;
        roadPose(*scene, section(raceState.cars[0].distance), 0, carPosition, roadForward,
                 roadSide);
        return atan2f(dotProduct(heading, roadSide), dotProduct(heading, roadForward));
    }

    void stopDrift() {
        driftDirection = 0;
        driftIdle = 0;
        raceState.drift = 0;
        steeringTap = {};
    }

    void toggleDrift() {
        if (raceState.phase != Running || cinematic()) {
            return;
        }
        if (driftDirection) {
            stopDrift();
        } else if (!airborne) {
            if (lastDirection) {
                driftDirection = lastDirection;
            } else {
                driftDirection = 1;
            }
            driftIdle = 0;
        }
    }

    void forwardDouble() {
        if (driftDirection) {
            stopDrift();
        } else {
            boost();
        }
    }

    void steerPress(int direction, uint32_t now, bool repeat) {
        if (raceState.phase != Running || airborne || cinematic() || !direction) {
            return;
        }
        if (direction < 0) {
            direction = -1;
        } else {
            direction = 1;
        }
        if (direction != lastDirection) {
            steeringTap = {};
            lastDirection = direction;
        }
        if (steeringTap.press(now, repeat)) {
            driftDirection = direction;
            driftIdle = 0;
        }
    }

    bool initialize(const Scene& trackScene, const Tuning& vehicleTuning) {
        if (!vehicleTuning.valid() || trackScene.sectionCount < 2 ||
            trackScene.sectionCount > 2000) {
            return false;
        }
        scene = &trackScene;
        tuning = vehicleTuning;
        length = 0;
        prefix[0] = 0;
        for (unsigned sectionIndex = 0; sectionIndex < trackScene.sectionCount;
             sectionIndex = sectionIndex + 1) {
            Vector3 segment =
                trackScene.sections[((sectionIndex + 1) % trackScene.sectionCount) * 9 + 4] -
                trackScene.sections[sectionIndex * 9 + 4];
            float segmentLength = sqrtf(dotProduct(segment, segment));
            if (segmentLength < 1) {
                return false;
            }
            length = length + segmentLength;
            prefix[sectionIndex + 1] = length;
        }
        reset();
        return true;
    }

    void reset() {
        raceState = RaceState{};
        resetVisual();
        raceState.transmission.topGear = tuning.count - 1;
        raceState.transmission.shiftDuration = 3;
        raceState.transmission.brakeForce = 32;
        for (int carIndex = 0; carIndex < 8; carIndex = carIndex + 1) {
            raceState.transmission.duration[carIndex] = tuning.duration[carIndex];
        }
        for (int opponentIndex = 1; opponentIndex < 8; opponentIndex = opponentIndex + 1) {
            raceState.cars[opponentIndex].distance = 320.f * opponentIndex;
            raceState.cars[opponentIndex].lane = ((opponentIndex % 3) - 1) * 230.f;
            raceState.cars[opponentIndex].lateral = raceState.cars[opponentIndex].lane;
        }
    }

    float section(float distance) const {
        while (distance < 0) {
            distance = distance + length;
        }
        while (distance >= length) {
            distance = distance - length;
        }
        int firstSection = 0;
        int endSection = scene->sectionCount;
        while (firstSection + 1 < endSection) {
            int middleSection = (firstSection + endSection) / 2;
            if (prefix[middleSection] <= distance) {
                firstSection = middleSection;
            } else {
                endSection = middleSection;
            }
        }
        return firstSection + (distance - prefix[firstSection]) /
                                  (prefix[firstSection + 1] - prefix[firstSection]);
    }

    float halfWidth(float distance) const {
        float sectionPosition = section(distance);
        int currentIndex = int(sectionPosition);
        int nextIndex = (currentIndex + 1) % scene->sectionCount;
        float fraction = sectionPosition - currentIndex;
        Vector3 currentWidth =
            scene->sections[currentIndex * 9 + 7] - scene->sections[currentIndex * 9 + 1];
        Vector3 nextWidth = scene->sections[nextIndex * 9 + 7] - scene->sections[nextIndex * 9 + 1];
        return high(120, (sqrtf(dotProduct(currentWidth, currentWidth)) * (1 - fraction) +
                          sqrtf(dotProduct(nextWidth, nextWidth)) * fraction) *
                                 .5f -
                             55);
    }

    float height(float distance) const {
        float sectionPosition = section(distance);
        int sectionIndex = int(sectionPosition);
        return scene->sections[sectionIndex * 9 + 4].coordinateY *
                   (1 - (sectionPosition - sectionIndex)) +
               scene->sections[((sectionIndex + 1) % scene->sectionCount) * 9 + 4].coordinateY *
                   (sectionPosition - sectionIndex);
    }

    float slope(float distance) const {
        return (height(distance + 80) - height(distance - 80)) / 160;
    }

    float segmentGrade(float distance) const {
        int sectionIndex = int(section(distance));
        return (scene->sections[((sectionIndex + 1) % scene->sectionCount) * 9 + 4].coordinateY -
                scene->sections[sectionIndex * 9 + 4].coordinateY) /
               (prefix[sectionIndex + 1] - prefix[sectionIndex]);
    }

    // Four chassis corners against the actual two road-edge polylines (vertices
    // 1 and 7). Comparing only the centre with an averaged width admits the nose
    // into scenery during drift, on asymmetric bends and while airborne.
    void containPlayer() {
        auto& player = raceState.cars[0];
        Vector3 centre;
        Vector3 roadForward;
        Vector3 roadSide;
        roadPose(*scene, section(player.distance), player.lateral, centre, roadForward, roadSide);
        if (airborne) {
            centre = flightPosition;
        }
        Vector3 front;
        if (airborne) {
            front = flightFront;
        } else {
            front = roadForward * cosf(yaw) + roadSide * sinf(yaw);
        }
        Vector3 across;
        if (airborne) {
            across = flightSide;
        } else {
            across = roadSide * cosf(yaw) - roadForward * sinf(yaw);
        }
        float baseHalfWidth;
        if (scene->carHalfWidth[0] > 0) {
            baseHalfWidth = scene->carHalfWidth[0];
        } else {
            baseHalfWidth = 40;
        }
        float halfCarWidth = baseHalfWidth + 6;
        float baseHalfLength;
        if (scene->carHalfLength[0] > 0) {
            baseHalfLength = scene->carHalfLength[0];
        } else {
            baseHalfLength = 79;
        }
        float halfCarLength = baseHalfLength + 6;
        int playerSection = int(section(player.distance));
        for (int pass = 0; pass < 2; pass = pass + 1) {
            float lower = -1e8f;
            float upper = 1e8f;
            for (int sideSign = -1; sideSign <= 1; sideSign = sideSign + 2) {
                for (int forwardSign = -1; forwardSign <= 1; forwardSign = forwardSign + 2) {
                    Vector3 point = centre + across * (halfCarWidth * sideSign) +
                                    front * (halfCarLength * forwardSign);
                    int nearest = playerSection;
                    float best = 1e30f;
                    for (int offset = -2; offset <= 2; offset = offset + 1) {
                        int currentIndex = (playerSection + offset + int(scene->sectionCount)) %
                                           scene->sectionCount;
                        int nextIndex = (currentIndex + 1) % scene->sectionCount;
                        Vector3 base = scene->sections[currentIndex * 9 + 4];
                        Vector3 segment = scene->sections[nextIndex * 9 + 4] - base;
                        segment.coordinateY = 0;
                        Vector3 offsetFromBase = point - base;
                        offsetFromBase.coordinateY = 0;
                        float projection =
                            clamp(dotProduct(offsetFromBase, segment) *
                                      reciprocal(high(1, dotProduct(segment, segment))),
                                  0, 1);
                        Vector3 delta = offsetFromBase - segment * projection;
                        float distanceSquared = dotProduct(delta, delta);
                        if (distanceSquared < best) {
                            best = distanceSquared;
                            nearest = currentIndex;
                        }
                    }
                    int next = (nearest + 1) % scene->sectionCount;
                    for (int edge = 1; edge <= 7; edge = edge + 6) {
                        Vector3 base = scene->sections[nearest * 9 + edge];
                        Vector3 edgeVector = scene->sections[next * 9 + edge] - base;
                        Vector3 edgeNormal =
                            normalized({edgeVector.coordinateZ, 0, -edgeVector.coordinateX});
                        if (dotProduct(scene->sections[nearest * 9 + 4] - base, edgeNormal) < 0) {
                            edgeNormal = edgeNormal * -1;
                        }
                        float coefficient = dotProduct(roadSide, edgeNormal);
                        float need = 3 - dotProduct(point - base, edgeNormal);
                        if (coefficient > .2f) {
                            lower = high(lower, need / coefficient);
                        } else if (coefficient < -.2f) {
                            upper = low(upper, need / coefficient);
                        }
                    }
                }
            }
            float correction;
            if (lower <= upper) {
                correction = clamp(0, lower, upper);
            } else {
                correction = (lower + upper) * .5f;
            }
            if (fabsf(correction) < .001f) {
                break;
            }
            centre = centre + roadSide * correction;
            player.lateral = player.lateral + correction;
            if (airborne) {
                flightPosition = flightPosition + roadSide * correction;
                float outward = dotProduct(flightVelocity, roadSide);
                if (outward * correction < 0) {
                    flightVelocity = flightVelocity - roadSide * outward;
                }
            }
        }
    }

    void flightStep(float elapsedSeconds) {
        auto& player = raceState.cars[0];
        float ground = height(player.distance);
        float speed = player.speed * (50.f / 3.6f);
        float surfaceVy = slope(player.distance) * speed;
        if (!airborne) {
            float grade = segmentGrade(player.distance);
            float incoming = (ground - height(player.distance - 240)) / 240;
            float separation = high(0, incoming - grade) * speed;
            // Release only AFTER entering a substantial downhill break. Lookahead is
            // merely a depth check; it must never launch the car while still climbing.
            // Small rolling crests and constant downhill slopes retain road contact.
            bool drop = grade <= -.10f && incoming - grade >= .06f &&
                        ground - height(player.distance + 900) >= 100;
            if (player.speed >= 140 && drop && separation * separation >= 2 * Gravity * 45 &&
                player.distance - lastLaunch > 1800) {
                // Preserve the incoming vertical momentum. There is no artificial upward
                // impulse: on a descending approach the car starts travelling downward.
                // Limit separation from the downhill surface at takeoff, rather than
                // clipping altitude in midair. Even a triple boost has a short, low arc.
                verticalSpeed =
                    low(incoming * speed, grade * speed + sqrtf(2 * FlightGravity * 78));
                lastLaunch = player.distance;
                climbSlope = 0;
                climbed = 0;
                airborne = true;
                flightTime = 0;
                jumps = jumps + 1;
                Vector3 roadForward;
                Vector3 roadSide;
                roadPose(*scene, section(player.distance), player.lateral, flightPosition,
                         roadForward, roadSide);
                flightVelocity = heading * speed;
                flightFront = roadForward * cosf(yaw) + roadSide * sinf(yaw);
                flightSide = roadSide * cosf(yaw) - roadForward * sinf(yaw);
                altitude = ground;
            } else {
                altitude = ground;
                verticalSpeed = surfaceVy;
            }
        } else {
            flightTime = flightTime + elapsedSeconds;
            flightPosition = flightPosition + flightVelocity * elapsedSeconds;
            altitude = altitude + (verticalSpeed * elapsedSeconds -
                                   .5f * FlightGravity * elapsedSeconds * elapsedSeconds);
            verticalSpeed = verticalSpeed - (FlightGravity * elapsedSeconds);
            Vector3 centre;
            Vector3 roadForward;
            Vector3 roadSide;
            roadPose(*scene, section(player.distance), 0, centre, roadForward, roadSide);
            player.lateral = dotProduct(flightPosition - centre, roadSide);
            if (altitude <= ground) {
                airborne = false;
                altitude = ground;
                verticalSpeed = surfaceVy;
                landings = landings + 1;
                landing = 1;
                player.lateral =
                    clamp(player.lateral, -halfWidth(player.distance), halfWidth(player.distance));
                player.steer = 0;
            }
        }
        maxLift = high(maxLift, altitude - ground);
    }

    void presentationStep(float elapsedSeconds) {
        // Critically damped camera motion, with a hard bound on following error.
        // Follow the actual car height, not a fraction of the gap above the road.
        float target = altitude;
        cameraHeightVelocity =
            cameraHeightVelocity +
            (((target - cameraHeight) * 144 - cameraHeightVelocity * 24) * elapsedSeconds);
        cameraHeight = cameraHeight + (cameraHeightVelocity * elapsedSeconds);
        float bounded = clamp(cameraHeight, target - 16, target + 16);
        if (bounded != cameraHeight) {
            cameraHeight = bounded;
            cameraHeightVelocity = clamp(cameraHeightVelocity, -1000, 1000);
        }
        float offset = -raceState.cars[0].steer * 9;
        cameraOffsetVelocity =
            cameraOffsetVelocity +
            (((offset - cameraOffset) * 100 - cameraOffsetVelocity * 20) * elapsedSeconds);
        cameraOffset = clamp(cameraOffset + cameraOffsetVelocity * elapsedSeconds, -10, 10);
        for (auto& particle : smoke) {
            if (particle.life > 0) {
                particle.age = particle.age + elapsedSeconds;
                if (particle.age >= particle.life) {
                    particle.life = 0;
                    continue;
                }
                particle.position = particle.position + particle.velocity * elapsedSeconds;
                particle.velocity = particle.velocity * (1 - elapsedSeconds * 1.1f);
                particle.velocity.coordinateY =
                    particle.velocity.coordinateY + (elapsedSeconds * 6);
            }
        }
        if (!airborne && !cinematic() && driftDirection && raceState.cars[0].speed > 70) {
            smokeClock = smokeClock + elapsedSeconds;
            if (smokeClock >= .025f) {
                smokeClock = smokeClock - .025f;
                CarView carViews[8];
                views(carViews);
                CarPose pose(*scene, carViews[0]);
                for (int wheel = -1; wheel <= 1; wheel = wheel + 2) {
                    auto& newParticle = smoke[smokeNext % 24];
                    smokeNext = smokeNext + 1;
                    float variation = float(smokeNext % 7) / 7;
                    newParticle.position =
                        pose.point({wheel * (scene->carHalfWidth[0] + 4), 14, 52});
                    newParticle.velocity =
                        pose.front * (raceState.cars[0].speed * (50.f / 3.6f) * .35f) +
                        pose.side * (wheel * (15 + variation * 9)) +
                        Vector3{0, 22 + variation * 8, 0};
                    newParticle.age = 0;
                    newParticle.life = .55f + variation * .16f;
                    newParticle.radius = 10 + variation * 4;
                    newParticle.phase = smokeNext * 2.4f;
                }
            }
        } else {
            smokeClock = 0;
        }
    }

    int rank(int car = 0) const {
        int position = 1;
        for (int carIndex = 0; carIndex < 8; carIndex = carIndex + 1) {
            if (carIndex != car &&
                (raceState.cars[carIndex].distance > raceState.cars[car].distance ||
                 (raceState.cars[carIndex].distance == raceState.cars[car].distance &&
                  carIndex < car))) {
                position = position + 1;
            }
        }
        return position;
    }

    int lap() const {
        return int(low(3, 1 + raceState.cars[0].distance / length));
    }

    void boost() {
        if (raceState.phase != Running || cinematic() || raceState.cars[0].crash > 0 ||
            raceState.charge < 1 || raceState.nitro >= 3) {
            return;
        }
        raceState.charge = raceState.charge - 1;
        raceState.nitro = raceState.nitro + 1;
        raceState.boost = 3.2f;
    }

    void crash(int carIndex) {
        if (carIndex == 0) {
            return;
        }
        Vehicle& opponent = raceState.cars[carIndex];
        if (opponent.crash > 0 || opponent.immune > 0) {
            return;
        }
        opponent.crash = 1.15f;
        opponent.immune = ShotDuration + 1;
        opponent.speed = opponent.speed * .94f;
        if (opponent.lateral >= raceState.cars[0].lateral) {
            opponent.steer = 1;
        } else {
            opponent.steer = -1;
        }
    }

    // Eight clusters per lap, three consecutive bottles on the same lane.
    float pickupDistance(int lap, int pickupIndex) const {
        return length * (lap + (pickupIndex / 3 + .5f) / (PickupCount / 3)) +
               (pickupIndex % 3 - 1) * 420;
    }

    float pickupLateral(int pickupIndex) const {
        int group = pickupIndex / 3;
        if (group % 3 == 0) {
            return 0;
        } else if (group % 3 == 1) {
            return (-1) * low(230, halfWidth(pickupDistance(0, group * 3 + 1)) * .48f);
        } else {
            return (1) * low(230, halfWidth(pickupDistance(0, group * 3 + 1)) * .48f);
        }
    }

    bool pickupActive(int lap, int pickupIndex) const {
        return lap >= 0 && lap < 3 && !(collected[lap] & (1u << pickupIndex));
    }

    float cashDistance(int lap, int pickupIndex) const {
        return length * (lap + (pickupIndex / 3 + 1.f) / (PickupCount / 3)) +
               (pickupIndex % 3 - 1) * 420 - 1600;
    }

    float cashLateral(int pickupIndex) const {
        return ((pickupIndex / 3) % 3 - 1) * 180.f;
    }

    bool cashActive(int lap, int pickupIndex) const {
        return lap >= 0 && lap < 3 && !(cashCollected[lap] & (1u << pickupIndex));
    }

    int pickupViews(PickupView* pickupViewsOutput, int maximum) const {
        int visibleCount = 0;
        float playerDistance = raceState.cars[0].distance;
        int lap = int(playerDistance / length);
        for (int lapIndex = lap; lapIndex < 3 && lapIndex <= lap + 1; lapIndex = lapIndex + 1) {
            for (int pickupIndex = 0; pickupIndex < PickupCount && visibleCount < maximum;
                 pickupIndex = pickupIndex + 1) {
                float trackDistance = pickupDistance(lapIndex, pickupIndex);
                if (pickupActive(lapIndex, pickupIndex) && trackDistance > playerDistance - 180 &&
                    trackDistance < playerDistance + 11000) {
                    pickupViewsOutput[visibleCount] = {section(trackDistance),
                                                       pickupLateral(pickupIndex),
                                                       raceState.ticks * .01f + pickupIndex, 0};
                    visibleCount = visibleCount + 1;
                }
                trackDistance = cashDistance(lapIndex, pickupIndex);
                if (visibleCount < maximum && cashActive(lapIndex, pickupIndex) &&
                    trackDistance > playerDistance - 180 &&
                    trackDistance < playerDistance + 11000) {
                    int pickupKind;
                    if (pickupIndex % 3 == 0) {
                        pickupKind = 1;
                    } else {
                        pickupKind = 2;
                    }
                    pickupViewsOutput[visibleCount] = {
                        section(trackDistance), cashLateral(pickupIndex),
                        raceState.ticks * .01f + pickupIndex, pickupKind};
                    visibleCount = visibleCount + 1;
                }
            }
        }
        return visibleCount;
    }

    // Exactly 10 ms. Drawing does not participate in this clock.
    void step(Input controls) {
        if (raceState.phase == Finished) {
            return;
        }
        raceState.ticks = raceState.ticks + 1;
        const float elapsedSeconds = .01f;
        if (raceState.phase == Countdown) {
            raceState.countdown = raceState.countdown - elapsedSeconds;
            if (raceState.countdown <= 0) {
                raceState.phase = Running;
                raceState.countdown = 0;
            }
            return;
        }
        bool automatic = cinematic();
        if (automatic) {
            automaticTicks = automaticTicks + 1;
            controls = {};
            stopDrift();
            shotTime = shotTime + elapsedSeconds;
            if (shotTime >= ShotDuration) {
                recover(shotVictim);
                shotVictim = -1;
                raceState.notice = 0;
            }
        }
        raceState.elapsed = raceState.elapsed + 10;
        raceState.notice = high(0, raceState.notice - elapsedSeconds);
        pickupNotice = high(0, pickupNotice - elapsedSeconds);
        cashNotice = high(0, cashNotice - elapsedSeconds);
        landing = high(0, landing - elapsedSeconds * 4);
        raceState.boost = high(0, raceState.boost - elapsedSeconds);
        if (raceState.boost == 0) {
            raceState.nitro = 0;
        }
        if (driftDirection) {
            if (fabsf(controls.steering) > .1f) {
                driftIdle = 0;
                if (controls.steering < 0) {
                    driftDirection = -1;
                } else {
                    driftDirection = 1;
                }
            } else {
                driftIdle = driftIdle + elapsedSeconds;
                if (driftIdle > 1) {
                    stopDrift();
                }
            }
        }
        Vehicle& player = raceState.cars[0];
        float previousDistances[8];
        for (int carIndex = 0; carIndex < 8; carIndex = carIndex + 1) {
            previousDistances[carIndex] = raceState.cars[carIndex].distance;
        }
        if (player.crash == 0) {
            auto& gearbox = raceState.transmission;
            if (raceState.nitro) {
                gearbox.flags = gearbox.flags | 4;
            } else {
                gearbox.flags = gearbox.flags & ~4u;
            }
            if (raceState.nitro) {
                gearbox.nitroLevel = raceState.nitro - 1;
            } else {
                gearbox.nitroLevel = 0;
            }
            if (raceState.ticks % 5 == 0) {
                if (gearbox.shiftTicks > 0) {
                    gearbox.shiftTicks = gearbox.shiftTicks - 1;
                }
                uint32_t bits;
                if (controls.brake) {
                    bits = 8;
                } else {
                    bits = 4;
                }
                gearbox.brake(bits);
                gearbox.advance(bits);
            }
            int gear = gearbox.gear;
            float gearProgress =
                clamp(float(gearbox.progress) / high(1, float(gearbox.duration[gear])), 0, 1);
            float target = tuning.speed[gear - 1] +
                           gearProgress * (tuning.speed[gear] - tuning.speed[gear - 1]);
            if (raceState.nitro) {
                target =
                    high(target, tuning.speed[tuning.count - 1] * (1 + .18f * raceState.nitro));
            }
            // Bounded acceleration prevents gearbox changes from teleporting speed.
            if (automatic) {
                player.speed = shotSpeed;
            } else if (!airborne) {
                int accelerationLimit;
                if (raceState.nitro) {
                    accelerationLimit = 120 + 30 * raceState.nitro;
                } else {
                    accelerationLimit = 40;
                }
                player.speed = player.speed + clamp(target - player.speed, -90 * elapsedSeconds,
                                                    accelerationLimit * elapsedSeconds);
            }
            if (!airborne) {
                float desired = clamp(controls.steering, -1, 1);
                player.steer = player.steer + ((desired - player.steer) * .14f);
                Vector3 playerCenter;
                Vector3 roadForward;
                Vector3 roadSide;
                roadPose(*scene, section(player.distance), 0, playerCenter, roadForward, roadSide);
                if (automatic) {
                    heading = roadForward;
                    player.steer = 0;
                    player.lateral = player.lateral + clamp(-player.lateral, -70 * elapsedSeconds,
                                                            70 * elapsedSeconds);
                } else {
                    float steeringRate;
                    if (driftDirection) {
                        steeringRate = .85f;
                    } else {
                        steeringRate = .75f;
                    }
                    float turn = player.steer * steeringRate * elapsedSeconds;
                    Vector3 side = {heading.coordinateZ, 0, -heading.coordinateX};
                    if (dotProduct(Vector3{roadForward.coordinateZ, 0, -roadForward.coordinateX},
                                   roadSide) < 0) {
                        side = side * -1;
                    }
                    heading = normalized(heading * cosf(turn) + side * sinf(turn));
                }
            }
            if (driftDirection && !airborne) {
                raceState.drift = raceState.drift + elapsedSeconds;
                raceState.charge = low(3, raceState.charge + elapsedSeconds * .13f);
            } else {
                raceState.drift = 0;
            }
        }
        for (int carIndex = 0; carIndex < 8; carIndex = carIndex + 1) {
            Vehicle& vehicle = raceState.cars[carIndex];
            vehicle.immune = high(0, vehicle.immune - elapsedSeconds);
            if (recovery[carIndex] > 0) {
                recovery[carIndex] = high(0, recovery[carIndex] - elapsedSeconds);
                if (recovery[carIndex] == 0) {
                    vehicle.lateral = clamp(vehicle.lane, -halfWidth(vehicle.distance) * .8f,
                                            halfWidth(vehicle.distance) * .8f);
                    vehicle.speed = 8;
                }
                continue;
            }
            if (vehicle.crash > 0) {
                if (carIndex == shotVictim) {
                    vehicle.crash = 1.15f * (1 - clamp(shotTime / ShotDuration, 0, .995f));
                } else {
                    vehicle.crash = high(0, vehicle.crash - elapsedSeconds);
                    if (vehicle.crash == 0) {
                        recover(carIndex);
                        continue;
                    }
                }
                if (carIndex == shotVictim) {
                    vehicle.speed = shotSpeed;
                } else {
                    vehicle.speed = high(40, vehicle.speed - 25 * elapsedSeconds);
                }
                vehicle.lateral = vehicle.lateral + (vehicle.steer * 100 * elapsedSeconds);
                if (vehicle.crash == 0) {
                    vehicle.lateral = clamp(vehicle.lateral, -halfWidth(vehicle.distance) * .8f,
                                            halfWidth(vehicle.distance) * .8f);
                }
            } else if (carIndex) {
                float gap = player.distance - vehicle.distance;
                float target = 170 + carIndex * 4 + clamp(gap * .004f, -35, 30);
                // Original cars, reconstructed lane following and overtaking.
                vehicle.speed = vehicle.speed + clamp(target - vehicle.speed, -70 * elapsedSeconds,
                                                      27 * elapsedSeconds);
                float lane = vehicle.lane;
                for (int otherIndex = 1; otherIndex < 8; otherIndex = otherIndex + 1) {
                    if (carIndex != otherIndex &&
                        raceState.cars[otherIndex].distance > vehicle.distance &&
                        raceState.cars[otherIndex].distance - vehicle.distance < 380 &&
                        fabsf(raceState.cars[otherIndex].lateral - lane) < 100) {
                        int laneOffset;
                        if (lane == 0) {
                            laneOffset = 230;
                        } else {
                            laneOffset = 0;
                        }
                        lane = -lane + laneOffset;
                        break;
                    }
                }
                vehicle.lateral =
                    vehicle.lateral +
                    clamp(lane - vehicle.lateral, -150 * elapsedSeconds, 150 * elapsedSeconds);
            }
            Vector3 targetPosition{};
            bool manualGround = carIndex == 0 && !automatic && !airborne;
            float progress = 1;
            if (carIndex == 0 && !automatic) {
                Vector3 centre;
                Vector3 roadForward;
                Vector3 roadSide;
                Vector3 before;
                Vector3 after;
                Vector3 unusedForward;
                Vector3 side;
                roadPose(*scene, section(vehicle.distance), vehicle.lateral, centre, roadForward,
                         roadSide);
                targetPosition =
                    centre + heading * (vehicle.speed * (50.f / 3.6f) * elapsedSeconds);
                roadPose(*scene, section(vehicle.distance - 2), vehicle.lateral, before,
                         unusedForward, side);
                roadPose(*scene, section(vehicle.distance + 2), vehicle.lateral, after,
                         unusedForward, side);
                // Invert the actual track-coordinate Jacobian. A dot product against the
                // smoothed tangent would still bend an unsteered car's world trajectory.
                Vector3 along = (after - before) * .25f;
                float determinant = along.coordinateX * roadSide.coordinateZ -
                                    along.coordinateZ * roadSide.coordinateX;
                if (fabsf(determinant) > .1f) {
                    float inverseDeterminant = reciprocal(determinant);
                    progress = (heading.coordinateX * roadSide.coordinateZ -
                                heading.coordinateZ * roadSide.coordinateX) *
                               inverseDeterminant;
                    if (!airborne) {
                        vehicle.lateral =
                            vehicle.lateral +
                            ((along.coordinateX * heading.coordinateZ -
                              along.coordinateZ * heading.coordinateX) *
                             inverseDeterminant * vehicle.speed * (50.f / 3.6f) * elapsedSeconds);
                    }
                } else {
                    progress = dotProduct(heading, roadForward);
                }
            }
            vehicle.distance = high(0, vehicle.distance + vehicle.speed * (50.f / 3.6f) *
                                                              elapsedSeconds * progress);
            if (manualGround) {
                // Correct the finite step across polygon joins, where the local derivative
                // alone accumulates a small sideways bias even with a constant heading.
                Vector3 centre;
                Vector3 roadForward;
                Vector3 roadSide;
                Vector3 before;
                Vector3 after;
                Vector3 unusedForward;
                Vector3 side;
                roadPose(*scene, section(vehicle.distance), vehicle.lateral, centre, roadForward,
                         roadSide);
                roadPose(*scene, section(vehicle.distance - 2), vehicle.lateral, before,
                         unusedForward, side);
                roadPose(*scene, section(vehicle.distance + 2), vehicle.lateral, after,
                         unusedForward, side);
                Vector3 along = (after - before) * .25f;
                Vector3 error = targetPosition - centre;
                float determinant = along.coordinateX * roadSide.coordinateZ -
                                    along.coordinateZ * roadSide.coordinateX;
                if (fabsf(determinant) > .1f) {
                    float inverseDeterminant = reciprocal(determinant);
                    vehicle.distance =
                        high(0, vehicle.distance + (error.coordinateX * roadSide.coordinateZ -
                                                    error.coordinateZ * roadSide.coordinateX) *
                                                       inverseDeterminant);
                    vehicle.lateral = vehicle.lateral + ((along.coordinateX * error.coordinateZ -
                                                          along.coordinateZ * error.coordinateX) *
                                                         inverseDeterminant);
                }
            }
            float edge = halfWidth(vehicle.distance);
            if ((carIndex || !airborne) && fabsf(vehicle.lateral) > edge) {
                vehicle.lateral = clamp(vehicle.lateral, -edge, edge);
            }
        }
        flightStep(elapsedSeconds);
        // Swept longitudinal overlap prevents tunnelling at low render frame rates.
        for (int opponentIndex = 1; opponentIndex < 8; opponentIndex = opponentIndex + 1) {
            Vehicle& opponent = raceState.cars[opponentIndex];
            float distanceGap = opponent.distance - player.distance;
            float previousGap = previousDistances[opponentIndex] - previousDistances[0];
            if (automatic || recovery[opponentIndex] > 0 || opponent.crash || player.crash ||
                opponent.immune || player.immune ||
                (airborne && altitude - height(player.distance) > 65)) {
                continue;
            }
            bool crossed =
                low(distanceGap, previousGap) < 155 && high(distanceGap, previousGap) > -155;
            if (crossed && fabsf(opponent.lateral - player.lateral) < 83) {
                crash(opponentIndex);
                raceState.takedowns = raceState.takedowns + 1;
                raceState.charge = low(3, raceState.charge + .85f);
                raceState.notice = 1.8f;
                if (!cinematic()) {
                    shotVictim = opponentIndex;
                    shotTime = 0;
                    shotSide = opponent.steer;
                    shotSpeed = player.speed;
                    opponent.speed = shotSpeed;
                    shotCount = shotCount + 1;
                    stopDrift();
                }
            } else if (previousGap > 0 && distanceGap <= 0 &&
                       fabsf(opponent.lateral - player.lateral) < 170) {
                raceState.charge = low(3, raceState.charge + .25f);
            }
        }
        for (int lapIndex = 0; lapIndex < 3; lapIndex = lapIndex + 1) {
            for (int pickupIndex = 0; pickupIndex < PickupCount; pickupIndex = pickupIndex + 1) {
                if (pickupActive(lapIndex, pickupIndex)) {
                    float pickupPosition = pickupDistance(lapIndex, pickupIndex);
                    if (previousDistances[0] - 120 <= pickupPosition &&
                        player.distance + 120 >= pickupPosition &&
                        fabsf(player.lateral - pickupLateral(pickupIndex)) < 100 &&
                        altitude - height(pickupPosition) < 120) {
                        collected[lapIndex] = collected[lapIndex] | (1u << pickupIndex);
                        pickups = pickups + 1;
                        raceState.charge = low(3, raceState.charge + 1);
                        pickupNotice = 1;
                    }
                }
            }
        }
        for (int lapIndex = 0; lapIndex < 3; lapIndex = lapIndex + 1) {
            for (int cashIndex = 0; cashIndex < PickupCount; cashIndex = cashIndex + 1) {
                if (cashActive(lapIndex, cashIndex)) {
                    float cashPosition = cashDistance(lapIndex, cashIndex);
                    if (previousDistances[0] - 120 <= cashPosition &&
                        player.distance + 120 >= cashPosition &&
                        fabsf(player.lateral - cashLateral(cashIndex)) < 100 &&
                        altitude - height(cashPosition) < 120) {
                        cashCollected[lapIndex] = cashCollected[lapIndex] | (1u << cashIndex);
                        if (cashIndex % 3 == 0) {
                            lastCash = 1000;
                        } else {
                            lastCash = 500;
                        }
                        cash = cash + lastCash;
                        cashPickups = cashPickups + 1;
                        cashNotice = 1;
                    }
                }
            }
        }
        // A full bar returns in twenty seconds, visibly and continuously, after boost.
        if (!raceState.nitro) {
            raceState.charge = low(3, raceState.charge + elapsedSeconds * .15f);
        }
        // Ordinary yaw follows the velocity heading. Drift adds sideslip explicitly;
        // do not use a large cosmetic rotation for an ordinary lane change.
        float targetSlip;
        if (driftDirection) {
            targetSlip = driftDirection * (.32f + .12f * fabsf(player.steer));
        } else {
            targetSlip = 0;
        }
        if (!airborne) {
            if (automatic) {
                syncHeading();
            }
            yawRate = yawRate + (((targetSlip - bodySlip) * 144 - yawRate * 24) * elapsedSeconds);
            bodySlip = bodySlip + (yawRate * elapsedSeconds);
            yaw = headingError() + bodySlip;
        } else {
            yawRate = 0;
        }
        if (!airborne) {
            float rollFactor;
            if (driftDirection) {
                rollFactor = .035f;
            } else {
                rollFactor = .06f;
            }
            roll = roll + ((-player.steer * rollFactor - roll) * .065f);
            float targetPitch;
            if (controls.brake) {
                targetPitch = .035f;
            } else if (raceState.nitro) {
                targetPitch = -.025f;
            } else {
                targetPitch = 0;
            }
            pitch = pitch + ((targetPitch - pitch) * .045f);
        }
        // Same world-space anchor for chassis and camera. Delayed lateral following
        // previously translated the entire car during yaw, faking a pivot behind it.
        cameraLateral = player.lateral;
        boostVisual = boostVisual + ((float(raceState.nitro > 0) - boostVisual) * .04f);
        driftVisual = driftVisual + ((float(driftDirection != 0) - driftVisual) * .07f);
        containPlayer();
        cameraLateral = player.lateral;
        presentationStep(elapsedSeconds);
        if (player.distance >= length * 3) {
            player.distance = length * 3;
            raceState.phase = Finished;
        }
    }

    void views(CarView* carViews) const {
        for (int carIndex = 0; carIndex < 8; carIndex = carIndex + 1) {
            const auto& vehicle = raceState.cars[carIndex];
            float crashProgress;
            if (vehicle.crash) {
                crashProgress = (1.15f - vehicle.crash) / 1.15f;
            } else {
                crashProgress = 0;
            }
            float crashEase = crashProgress * crashProgress * (3 - 2 * crashProgress);
            carViews[carIndex] = CarView{};
            carViews[carIndex].visible = recovery[carIndex] <= 0;
            carViews[carIndex].section = section(vehicle.distance);
            carViews[carIndex].lateral = vehicle.lateral;
            carViews[carIndex].model = carIndex;
            carViews[carIndex].rank = rank(carIndex);
            if (carIndex) {
                if (vehicle.crash) {
                    carViews[carIndex].yaw = crashEase * 6.8f * vehicle.steer;
                } else {
                    carViews[carIndex].yaw = vehicle.steer * .12f;
                }
            } else {
                carViews[carIndex].yaw = yaw;
            }
            if (carIndex) {
                if (vehicle.crash) {
                    carViews[carIndex].roll = sinf(crashProgress * 3.14159f) * 2.8f * vehicle.steer;
                } else {
                    carViews[carIndex].roll = 0;
                }
            } else {
                carViews[carIndex].roll = roll;
            }
            if (carIndex) {
                carViews[carIndex].pitch = -atan2f(slope(vehicle.distance), 1);
            } else if (airborne) {
                carViews[carIndex].pitch =
                    pitch -
                    atan2f(verticalSpeed /
                               high(1, sqrtf(dotProduct(flightVelocity, flightVelocity))),
                           1) +
                    landing * .025f;
            } else {
                carViews[carIndex].pitch =
                    pitch - atan2f(slope(vehicle.distance), 1) + landing * .025f;
            }
            if (vehicle.crash) {
                carViews[carIndex].lift = sinf(crashProgress * 3.14159f) * 110;
            } else {
                carViews[carIndex].lift = 0;
            }
            carViews[carIndex].wreck = crashProgress;
            carViews[carIndex].cameraLateral = cameraLateral;
            if (cinematic() && carIndex == shotVictim) {
                carViews[carIndex].lateral =
                    carViews[carIndex].lateral + (crashEase * 110 * shotSide);
                carViews[carIndex].lift = sinf(crashProgress * 3.14159f) * 145;
                if (scene->carCount == 16) {
                    carViews[carIndex].model = carIndex + 8;
                }
            }
            if (carIndex) {
                carViews[carIndex].boost = 0;
            } else {
                carViews[carIndex].boost = raceState.nitro;
            }
            carViews[carIndex].boostVisual = boostVisual;
            carViews[carIndex].time = raceState.ticks * .01f;
            if (carIndex || airborne) {
                carViews[carIndex].drift = 0;
            } else {
                carViews[carIndex].drift = driftVisual;
            }
            if (carIndex == 0 && airborne) {
                carViews[carIndex].lift = high(0, altitude - height(vehicle.distance));
                carViews[carIndex].flying = true;
                carViews[carIndex].position = {flightPosition.coordinateX, altitude,
                                               flightPosition.coordinateZ};
                carViews[carIndex].flightFront = flightFront;
                carViews[carIndex].flightSide = flightSide;
            }
            if (carIndex == 0) {
                carViews[carIndex].manualCamera = true;
                carViews[carIndex].cameraFront = heading;
                carViews[carIndex].cameraHeight = cameraHeight;
                carViews[carIndex].cameraOffset = cameraOffset;
            }
        }
        if (cinematic()) {
            float enter = clamp(shotTime / .18f, 0, 1);
            float leave = clamp((ShotDuration - shotTime) / .45f, 0, 1);
            float shotWeight = low(enter, leave);
            shotWeight = shotWeight * shotWeight * (3 - 2 * shotWeight);
            auto& shot = carViews[0];
            const auto& victim = carViews[shotVictim];
            shot.shotCar = shotVictim;
            shot.shotBlend = shotWeight;
            shot.shotSection = victim.section;
            shot.shotLateral = victim.lateral;
            shot.shotLift = victim.lift;
            shot.shotSide = shotSide;
            shot.shotProgress = shotTime / ShotDuration;
        }
    }

    bool restore(const RaceState& savedState) {
        if (savedState.phase < Countdown || savedState.phase > Finished || savedState.nitro < 0 ||
            savedState.nitro > 3 || !savedState.transmission.valid() ||
            savedState.transmission.topGear != tuning.count - 1) {
            return false;
        }
        auto bounded = [](float value, float minimum, float maximum) {
            return value >= minimum && value <= maximum;
        };
        if (!bounded(savedState.countdown, 0, 3.1f) || !bounded(savedState.boost, 0, 3.3f) ||
            !bounded(savedState.charge, 0, 3) || !bounded(savedState.drift, 0, 100000) ||
            !bounded(savedState.notice, 0, 3)) {
            return false;
        }
        for (auto& vehicle : savedState.cars) {
            if (!bounded(vehicle.distance, 0, length * 10) ||
                !bounded(vehicle.lateral, -10000, 10000) || !bounded(vehicle.speed, 0, 700) ||
                !bounded(vehicle.steer, -1.01f, 1.01f) || !bounded(vehicle.crash, 0, 1.16f) ||
                !bounded(vehicle.immune, 0, 3) || !bounded(vehicle.lane, -10000, 10000)) {
                return false;
            }
        }
        for (int carIndex = 0; carIndex < 8; carIndex = carIndex + 1) {
            if (savedState.transmission.duration[carIndex] != tuning.duration[carIndex]) {
                return false;
            }
        }
        if (savedState.transmission.progress < 0 || savedState.transmission.progress > 100000 ||
            savedState.transmission.shiftTicks < 0 || savedState.transmission.shiftTicks > 10 ||
            savedState.transmission.brakeRamp < 0 || savedState.transmission.brakeRamp > 50) {
            return false;
        }
        raceState = savedState;
        raceState.cars[0].immune = 0;
        raceState.cars[0].crash = 0;
        resetVisual();
        for (int lapIndex = 0; lapIndex < 3; lapIndex = lapIndex + 1) {
            for (int pickupIndex = 0; pickupIndex < PickupCount; pickupIndex = pickupIndex + 1) {
                if (pickupDistance(lapIndex, pickupIndex) < raceState.cars[0].distance - 120) {
                    collected[lapIndex] = collected[lapIndex] | (1u << pickupIndex);
                }
            }
        }
        for (int lapIndex = 0; lapIndex < 3; lapIndex = lapIndex + 1) {
            for (int cashIndex = 0; cashIndex < PickupCount; cashIndex = cashIndex + 1) {
                if (cashDistance(lapIndex, cashIndex) < raceState.cars[0].distance - 120) {
                    cashCollected[lapIndex] = cashCollected[lapIndex] | (1u << cashIndex);
                }
            }
        }
        return true;
    }
};

inline uint32_t crc32(const void* bytes, size_t count) {
    auto* byteCursor = (const uint8_t*)bytes;
    uint32_t checksum = ~0u;
    while (count > 0) {
        count = count - 1;

        checksum = checksum ^ *byteCursor;
        byteCursor = byteCursor + 1;
        for (int bitIndex = 0; bitIndex < 8; bitIndex = bitIndex + 1) {
            checksum = (checksum >> 1) ^ (0xedb88320u & uint32_t(-int32_t(checksum & 1)));
        }
    }
    return ~checksum;
}

struct Save {
    uint32_t magic = 0x34534146;
    uint32_t version = 1;
    uint32_t sequence = 0;
    uint32_t bestMs = 0;
    uint32_t graphics = 0;
    RaceState race;
    uint32_t checksum = 0;

    void seal() {
        checksum = crc32(this, offsetof(Save, checksum));
    }

    bool valid() const {
        return magic == 0x34534146 && version == 1 && graphics <= 2 &&
               checksum == crc32(this, offsetof(Save, checksum));
    }
};

// Optional companion to the unchanged v1 race save. Sequence/CRC pair the
// two files; an interrupted write can never attach another race's rewards.
struct Rewards {
    uint32_t magic = 0x34525741;
    uint32_t sequence = 0;
    uint32_t cash = 0;
    uint32_t cashPickups = 0;
    uint32_t cashCollected[3]{};
    uint32_t nitroCollected[3]{};
    uint32_t pickups = 0;
    uint32_t checksum = 0;

    void capture(const Race& currentRace, uint32_t saveSequence) {
        sequence = saveSequence;
        cash = currentRace.cash;
        cashPickups = currentRace.cashPickups;
        pickups = currentRace.pickups;
        memcpy(cashCollected, currentRace.cashCollected, sizeof(cashCollected));
        memcpy(nitroCollected, currentRace.collected, sizeof(nitroCollected));
        checksum = crc32(this, offsetof(Rewards, checksum));
    }

    bool valid(uint32_t saveSequence) const {
        return magic == 0x34525741 && sequence == saveSequence && cashPickups <= 72 &&
               pickups <= 72 && cash <= 72000 &&
               checksum == crc32(this, offsetof(Rewards, checksum));
    }

    void restore(Race& currentRace) const {
        currentRace.cash = cash;
        currentRace.cashPickups = cashPickups;
        currentRace.pickups = pickups;
        memcpy(currentRace.cashCollected, cashCollected, sizeof(cashCollected));
        memcpy(currentRace.collected, nitroCollected, sizeof(nitroCollected));
    }
};

struct Motion {
    uint32_t magic = 0x354d5341;
    uint32_t sequence = 0;
    uint32_t air = 0;
    Vector3 heading{};
    float slip = 0;
    float rate = 0;
    float climbed = 0;
    float slope = 0;
    float launch = 0;
    float altitude = 0;
    float verticalVelocity = 0;
    float time = 0;
    Vector3 position{};
    Vector3 velocity{};
    Vector3 front{};
    Vector3 side{};
    uint32_t checksum = 0;

    void capture(const Race& currentRace, uint32_t saveSequence) {
        sequence = saveSequence;
        air = currentRace.airborne;
        heading = currentRace.heading;
        slip = currentRace.bodySlip;
        rate = currentRace.yawRate;
        climbed = currentRace.climbed;
        slope = currentRace.climbSlope;
        launch = currentRace.lastLaunch;
        altitude = currentRace.altitude;
        verticalVelocity = currentRace.verticalSpeed;
        time = currentRace.flightTime;
        position = currentRace.flightPosition;
        velocity = currentRace.flightVelocity;
        front = currentRace.flightFront;
        side = currentRace.flightSide;
        checksum = crc32(this, offsetof(Motion, checksum));
    }

    bool valid(uint32_t saveSequence) const {
        return magic == 0x354d5341 && sequence == saveSequence && air <= 1 &&
               dotProduct(heading, heading) > .99f && dotProduct(heading, heading) < 1.01f &&
               fabsf(slip) < 2 && fabsf(rate) < 100 && fabsf(altitude) < 1000000 &&
               fabsf(verticalVelocity) < 100000 &&
               checksum == crc32(this, offsetof(Motion, checksum));
    }

    void restore(Race& currentRace) const {
        currentRace.heading = heading;
        currentRace.bodySlip = slip;
        currentRace.yawRate = rate;
        currentRace.climbed = climbed;
        currentRace.climbSlope = slope;
        currentRace.lastLaunch = launch;
        currentRace.airborne = air;
        currentRace.altitude = altitude;
        currentRace.verticalSpeed = verticalVelocity;
        currentRace.flightTime = time;
        currentRace.flightPosition = position;
        currentRace.flightVelocity = velocity;
        currentRace.flightFront = front;
        currentRace.flightSide = side;
        currentRace.yaw = currentRace.headingError() + slip;
        currentRace.cameraHeight = altitude;
        currentRace.cameraHeightVelocity = 0;
    }
};
} // namespace asphalt4
