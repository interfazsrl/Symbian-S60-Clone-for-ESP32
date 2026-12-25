#pragma once
#include "snakes_resources.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace snakes {
// The reverse-engineered data remains distinct from provisional game rules.
// DAT geometry and LSC activation chains are consumed verbatim. Timed/counted
// script events, generators and the original fixed-point timing still need
// reference validation; this is not an assertion of bit-identical gameplay.
class Engine {
  public:
    enum Phase {
        Ready,
        Playing,
        Paused,
        Dead,
        Complete,
        Dying
    };

    Level level;
    std::string levelName;
    Phase phase = Ready;
    std::vector<uint64_t> tiles;
    std::vector<Cell> body;

    struct Trigger {
        int id = 0;
        int point = -1;
        int initial = 0;
        bool active = false;
        char mode = 's';
        int delay = 0;
        std::string next;
    };

    std::vector<Trigger> triggers;
    std::vector<int8_t> pickupTypes;
    int lengthQuarters = 5;
    int growTo = 15;
    int pendingGrowth = 0;
    int substep = 0;
    int pathStart = -1;
    uint32_t controlMs = 0;
    uint32_t controlTicks = 0;
    float speed = 3.f;
    int heading = 0;
    int queuedTurn = 0;
    int energy = 100;
    int lives = 3;
    int boost = 100;
    int shield = 0;
    int multiplier = 1;
    int progress = 0;
    uint32_t score = 0;
    uint32_t elapsed = 0;
    uint32_t steps = 0;
    float fraction = 0;
    bool changed = false;
    bool complexScripts = false;
    uint32_t accumulator = 0;
    uint32_t deathMs = 0;
    int deathFrame = -1;
    bool segmentReady = false;
    static constexpr int BodyLimit = 18;
    // Transient feedback is deliberately not replayed when loading a checkpoint.
    int lifeChange = 0;
    int lastPickup = -1;
    uint32_t lifeChangedAt = 0;
    uint32_t pickupAt = 0;
    static constexpr uint32_t LifeAnimationMs = 1200;

    bool terminal() const {
        return phase == Dead || phase == Complete;
    }

    bool snakeVisible() const {
        return phase != Dead && deathFrame < 0;
    }

    bool deathEffectVisible() const {
        return phase == Dying && deathFrame >= 0 && deathFrame < 25;
    }

    static int wrap(int value, int bound) {
        value = value % bound;
        if (value < 0) {
            return value + bound;
        }
        return value;
    }

    int directions() const {
        if (level.hexagonal) {
            return 6;
        }
        return 4;
    }

    Cell neighbour(Cell cell, int directionIndex) const {
        if (!level.hexagonal) {
            static constexpr int columnOffsets[4] = {0, 1, 0, -1};
            static constexpr int rowOffsets[4] = {-1, 0, 1, 0};
            cell.coordinateX =
                wrap(int(cell.coordinateX) + columnOffsets[wrap(directionIndex, 4)], level.width);
            cell.coordinateZ =
                wrap(int(cell.coordinateZ) + rowOffsets[wrap(directionIndex, 4)], level.depth);
        } else {
            static constexpr int columnOffsets[2][6] = {{0, 1, 0, -1, -1, -1}, {1, 1, 1, 0, -1, 0}};
            static constexpr int rowOffsets[6] = {-1, 0, 1, 1, 0, -1};
            int rowParity = cell.coordinateZ & 1;
            directionIndex = wrap(directionIndex, 6);
            cell.coordinateX =
                wrap(int(cell.coordinateX) + columnOffsets[rowParity][directionIndex], level.width);
            cell.coordinateZ =
                wrap(int(cell.coordinateZ) + rowOffsets[directionIndex], level.depth);
        }
        return cell;
    }

    Vec3 direction(int headingIndex) const {
        float angleRadians;
        if (level.hexagonal) {
            angleRadians = (headingIndex * 60.f - 30.f) * .01745329252f;
        } else {
            angleRadians = headingIndex * 1.570796327f;
        }
        return {sinf(angleRadians), 0, -cosf(angleRadians)};
    }

    uint64_t flags(Cell cell) const {
        return tiles[level.index(cell)];
    }

    void parseScript() {
        triggers.clear();
        complexScripts = false;
        pickupTypes.assign(tiles.size(), 0);
        size_t lineStart = 0;
        while (lineStart < level.script.size()) {
            size_t lineEnd = level.script.find('\n', lineStart);
            if (lineEnd == std::string::npos) {
                lineEnd = level.script.size();
            }
            std::string line = level.script.substr(lineStart, lineEnd - lineStart);
            lineStart = lineEnd + 1;
            // Native 0x3d290 resolves p:index through the waypoint table (+0xc10),
            // not the shorter pickup-only group. They coincide only in level one.
            int waypointIndex = 0;
            int pickupKind = 0;
            if (sscanf(line.c_str(), " p:%d,%d", &waypointIndex, &pickupKind) == 2) {
                if (waypointIndex >= 0 && waypointIndex < int(level.waypoints.size()) &&
                    pickupKind >= 0 && pickupKind <= 12) {
                    pickupTypes[level.index(level.waypoints[waypointIndex])] = pickupKind;
                }
                continue;
            }
            auto firstCharacter = line.find_first_not_of(" \t\r");
            if (firstCharacter == std::string::npos || line[firstCharacter] < '0' ||
                line[firstCharacter] > '9') {
                continue;
            }
            std::vector<std::string> fields;
            size_t fieldStart = 0;
            for (int fieldIndex = 0; fieldIndex < 6; fieldIndex = fieldIndex + 1) {
                auto separator = line.find(',', fieldStart);
                size_t fieldLength = std::string::npos;
                if (separator != std::string::npos) {
                    fieldLength = separator - fieldStart;
                }
                auto field = line.substr(fieldStart, fieldLength);
                auto firstNonSpace = field.find_first_not_of(" \t\r");
                auto lastNonSpace = field.find_last_not_of(" \t\r");
                if (firstNonSpace == std::string::npos) {
                    fields.push_back("");
                } else {
                    fields.push_back(field.substr(firstNonSpace, lastNonSpace - firstNonSpace + 1));
                }
                if (separator == std::string::npos) {
                    break;
                }
                fieldStart = separator + 1;
            }
            if (fields.size() != 6 || triggers.size() >= 512) {
                complexScripts = true;
                continue;
            }
            Trigger triggerEntry;
            triggerEntry.id = atoi(fields[0].c_str());
            if (fields[1] == "x") {
                triggerEntry.point = -1;
            } else {
                triggerEntry.point = atoi(fields[1].c_str());
            }
            triggerEntry.initial = atoi(fields[2].c_str());
            triggerEntry.active = triggerEntry.initial != 0;
            triggerEntry.next = fields[3];
            if (fields[4].empty()) {
                triggerEntry.mode = 's';
            } else {
                triggerEntry.mode = fields[4][0];
            }
            triggerEntry.delay = atoi(fields[5].c_str());
            if (triggerEntry.point >= int(level.waypoints.size()) || triggerEntry.point < -1) {
                complexScripts = true;
                continue;
            }
            if (triggerEntry.mode != 's') {
                complexScripts = true;
            }
            triggers.push_back(triggerEntry);
        }
    }

    bool load(const Pack& pack, const char* name, bool reset = true) {
        if (!name || strlen(name) > 48) {
            return false;
        }
        Bytes levelData = pack.get((std::string("level/") + name).c_str());
        Level nextLevel;
        if (!levelData || !nextLevel.open(levelData) || nextLevel.groups[11].empty()) {
            return false;
        }
        level = std::move(nextLevel);
        levelName = name;
        tiles.assign(size_t(level.width) * level.depth * level.layers, 0);
        for (int groupIndex = 0; groupIndex < 37; groupIndex = groupIndex + 1) {
            for (auto cell : level.groups[groupIndex]) {
                auto& tileFlags = tiles[level.index(cell)];
                tileFlags = tileFlags | (uint64_t(1) << groupIndex);
            }
        }
        parseScript();
        if (level.hexagonal) {
            heading = wrap(int(level.controls[0]) - 0x81, 6);
        } else if (level.controls[0] == 2) {
            heading = 1;
        } else if (level.controls[0] == 4) {
            heading = 2;
        } else if (level.controls[0] == 8) {
            heading = 3;
        } else {
            heading = 0;
        }
        queuedTurn = 0;
        energy = 100;
        boost = 100;
        shield = 0;
        multiplier = 1;
        progress = 0;
        elapsed = 0;
        steps = 0;
        accumulator = 0;
        fraction = 0;
        lengthQuarters = 5;
        growTo = 15;
        pendingGrowth = 0;
        substep = 0;
        pathStart = -1;
        deathMs = 0;
        controlTicks = 0;
        controlMs = 0;
        deathFrame = -1;
        segmentReady = false;
        speed = baseSpeed();
        lifeChange = 0;
        lifeChangedAt = 0;
        lastPickup = -1;
        pickupAt = 0;
        body.clear();
        Cell startingCell = level.groups[11][0];
        int initialCellCount = 2;
        for (int cellIndex = 0; cellIndex < initialCellCount; cellIndex = cellIndex + 1) {
            body.push_back(startingCell);
            startingCell = neighbour(startingCell, heading + directions() / 2);
        }
        if (reset) {
            score = 0;
            lives = 3;
        }
        phase = Playing;
        collect(body.front());
        changed = true;
        return true;
    }

    bool available(Cell cell) const {
        bool mapped = false;
        for (const auto& triggerEntry : triggers) {
            if (triggerEntry.point >= 0 && level.waypoints[triggerEntry.point] == cell) {
                mapped = true;
                if (triggerEntry.active && triggerEntry.initial != 2) {
                    return true;
                }
            }
        }
        return !mapped;
    }

    void activate(const std::string& activationList) {
        // Native 0x395c4: & activates every target, | chooses one, ! and ~
        // deactivate targets. Its exact PRNG sequence is not reproduced here.
        if (activationList.empty() || activationList == "x" || activationList == "X") {
            return;
        }
        char operation = activationList[0];
        size_t cursor;
        if ((operation == '&' || operation == '|' || operation == '!' || operation == '~')) {
            cursor = 1;
        } else {
            cursor = 0;
        }
        std::vector<int> triggerIds;
        while (cursor < activationList.size()) {
            char* numberEnd = nullptr;
            long triggerId = strtol(activationList.c_str() + cursor, &numberEnd, 10);
            if (numberEnd == activationList.c_str() + cursor) {
                complexScripts = true;
                return;
            }
            triggerIds.push_back(int(triggerId));
            cursor = size_t(numberEnd - activationList.c_str());
            if (cursor == activationList.size()) {
                break;
            }
            if (activationList[cursor] != ':') {
                complexScripts = true;
                return;
            }
            cursor = cursor + 1;
        }
        size_t selectedIndex = 0;
        if (operation == '|' && !triggerIds.empty()) {
            uint32_t randomState = elapsed ^ (steps * 0x9e3779b9u) ^ score;
            randomState = randomState ^ (randomState << 13);
            randomState = randomState ^ (randomState >> 17);
            randomState = randomState ^ (randomState << 5);
            selectedIndex = randomState % triggerIds.size();
        }
        for (size_t triggerIndex = 0; triggerIndex < triggerIds.size();
             triggerIndex = triggerIndex + 1) {
            if (operation != '|' || triggerIndex == selectedIndex) {
                for (auto& triggerEntry : triggers) {
                    if (triggerEntry.id == triggerIds[triggerIndex]) {
                        triggerEntry.active = operation != '~' && operation != '!';
                    }
                }
            }
        }
    }

    void trigger(Cell cell) {
        std::vector<std::string> activations;
        for (auto& triggerEntry : triggers) {
            if (triggerEntry.active && triggerEntry.point >= 0 &&
                level.waypoints[triggerEntry.point] == cell) {
                triggerEntry.active = false;
                activations.push_back(triggerEntry.next);
            }
        }
        for (auto& activationList : activations) {
            activate(activationList);
        }
    }

    // Original DAT speed sequence is 30,35,40,45,50 (then stage-specific).
    // Original loader divides it by 10 and 5; movement divides by four, and the
    // engine calls movement four times per update (0x29948). SnakeSpeed is a
    // configuration multiplier, not an imported timer. The 20 Hz update cadence
    // still requires independent validation against the original callback.
    // Relative stage progression is recovered; absolute timing remains provisional.
    float baseSpeed() const {
        return std::max(1.f, float(level.parameters[1]) / 10.f);
    }

    // Original input 0x41530..0x41760 replaces desired heading relative to the
    // actual heading. A second press may correct a pending turn; it is not lost
    // and does not accumulate multiple turns at the next cell.
    void turn(int delta) {
        if (phase == Playing) {
            if (delta < 0) {
                delta = -1;
            } else {
                delta = 1;
            }
            if (fraction < .00001f) {
                heading = wrap(heading + delta, directions());
                segmentReady = false;
            } else {
                queuedTurn = delta;
            }
        }
    }

    void pause() {
        if (phase == Playing) {
            phase = Paused;
            changed = true;
        }
    }

    void resume() {
        if (phase == Paused) {
            phase = Playing;
            changed = true;
        }
    }

    void changeLives(int delta) {
        int before = lives;
        lives = std::max(0, std::min(99, lives + delta));
        lifeChange = lives - before;
        lifeChangedAt = elapsed;
        changed = true;
    }

    void die() {
        if (phase == Dying || phase == Dead) {
            return;
        }
        energy = 0;
        changeLives(-1);
        phase = Dying;
        deathMs = 0;
        deathFrame = -1;
        queuedTurn = 0;
        pendingGrowth = 0;
        growTo = 0;
        changed = true;
    }

    int deathReduction() const {
        if (lengthQuarters > 4) {
            return std::min(4, lengthQuarters - 4);
        }
        return 1;
    }

    float visibleLengthQuarters() const {
        if (phase == Dying) {
            return std::max(1.f, lengthQuarters - deathReduction() * (deathMs / 50.f));
        }
        return float(lengthQuarters);
    }

    void tickDeath(uint32_t remainingMs) {
        // Native 0x43bb4 removes four quarter-segments per engine update, clamps
        // at four, then removes one until final death (0x43b24). Keep the head at
        // the impact point while the tail contracts; do not open Pause immediately.
        while (remainingMs && phase == Dying) {
            uint32_t stepMs = std::min<uint32_t>(remainingMs, 50 - deathMs);
            remainingMs = remainingMs - stepMs;
            deathMs = deathMs + stepMs;
            elapsed = elapsed + stepMs;
            if (deathMs == 50) {
                deathMs = 0;
                if (deathFrame < 0) {
                    lengthQuarters = std::max(1, lengthQuarters - deathReduction());
                    if (lengthQuarters == 1) {
                        deathFrame = 0;
                    }
                } else {
                    deathFrame = deathFrame + 1;
                    if (deathFrame >= 25) {
                        phase = Dead;
                    }
                }
                changed = true;
            }
        }
    }

    void syncEnergy() {
        energy = std::max(0, (lengthQuarters - 4) * 100 / 59);
    }

    void damage(int amount) {
        // Original 0x4288c: full-energy growth absorbs one hit. Otherwise damage
        // shrinks the body, stopping at four quarter-segments on a non-fatal hit.
        if (growTo == 63) {
            growTo = 0;
            return;
        }
        if (lengthQuarters > 4) {
            amount = std::min(amount, lengthQuarters - 4);
        }
        lengthQuarters = lengthQuarters - amount;
        syncEnergy();
        if (lengthQuarters < 4) {
            die();
        }
    }

    int pickupType(Cell cell) const {
        if (pickupTypes.empty()) {
            return 0;
        }
        return pickupTypes[level.index(cell)];
    }

    void award(int value) {
        if (value <= 0) {
            return;
        }
        score = score + (value * multiplier);
        progress = progress + value;
    }

    void collect(Cell cell) {
        uint64_t cellFlags = flags(cell);
        constexpr uint64_t pickupMask = (1ull << 15) | (((1ull << 36) - 1) & ~((1ull << 24) - 1));
        if (!(cellFlags & pickupMask) || !available(cell)) {
            return;
        }
        if (cellFlags & (1ull << 15)) {
            lastPickup = pickupType(cell);
        } else if (cellFlags & (1ull << 35)) {
            lastPickup = 35;
        } else {
            lastPickup = 24;
        }
        pickupAt = elapsed;
        if (cellFlags & (1ull << 15)) {
            // Original effect switch 0x434ec and score switch 0x3901c.
            switch (pickupType(cell)) {
                case 0:
                case 9:
                case 12:
                    pendingGrowth = 1;
                    award(5);
                    break;
                case 1:
                    growTo = 63;
                    award(200);
                    break;
                case 2:
                    boost = std::min(100, boost + 10);
                    award(5);
                    break;
                case 3:
                    boost = 100;
                    award(200);
                    break;
                case 4:
                    award(5);
                    complexScripts = true;
                    break;
                case 5:
                    shield = 8000;
                    award(100);
                    break;
                case 6:
                case 7:
                    award(100);
                    complexScripts = true;
                    break;
                default:
                    complexScripts = true;
                    break;
            }
        }
        if (cellFlags & (1ull << 35)) {
            changeLives(1);
        }
        trigger(cell);
        bool scripted = false;
        for (const auto& triggerEntry : triggers) {
            scripted =
                scripted | (triggerEntry.point >= 0 && level.waypoints[triggerEntry.point] == cell);
        }
        if (!scripted) {
            auto& tileFlags = tiles[level.index(cell)];
            tileFlags = tileFlags & ~pickupMask;
        }
    }

    bool tailAt(Cell cell) const {
        float occupiedCells = lengthQuarters * .25f;
        for (size_t segmentIndex = 1;
             segmentIndex < body.size() && float(segmentIndex + 1) < occupiedCells;
             segmentIndex = segmentIndex + 1) {
            if (body[segmentIndex] == cell) {
                return true;
            }
        }
        return false;
    }

    void path(Cell cell) {
        auto cellFlags = flags(cell);
        int tier = std::min(3, lengthQuarters >> 4);
        int points = level.settings[2 + tier];
        if (cellFlags & ((1ull << 5) | (1ull << 6))) {
            int cellIndex = level.index(cell);
            award(points);
            if (pathStart >= 0 && cellIndex != pathStart) {
                award(level.settings[6]);
                multiplier = std::min(99, multiplier + 1);
            }
            pathStart = cellIndex;
        } else if (cellFlags & (1ull << 4)) {
            award(points);
        } else {
            pathStart = -1;
            multiplier = 1;
        }
    }

    bool prepareSegment() {
        if (phase != Playing || body.empty()) {
            return false;
        }
        if (segmentReady) {
            return true;
        }
        // Resolve the destination before displaying travel through it. Checking a
        // solid tile after a whole visible segment caused penetration and a snap
        // back. This mirrors the native candidate-cell test at 0x42e40..0x430b8.
        Cell nextCell = neighbour(body.front(), heading);
        auto nextFlags = flags(nextCell);
        if (nextFlags & 1) {
            if (!shield) {
                damage(2);
            }
            auto& tileFlags = tiles[level.index(nextCell)];
            tileFlags = tileFlags & ~1ull;
        }
        if (nextFlags & 2) {
            if (!shield) {
                damage(16);
            }
            if (phase != Playing) {
                return false;
            }
            // Solid geometry remains blocked even with a shield. Find a legal turn,
            // rather than always turning right into another wall or the body.
            int preferredTurn;
            if (queuedTurn) {
                preferredTurn = queuedTurn;
            } else if ((steps & 1)) {
                preferredTurn = 1;
            } else {
                preferredTurn = -1;
            }
            bool found = false;
            for (int turnDistance = 1; turnDistance < directions() && !found;
                 turnDistance = turnDistance + 1) {
                for (int sign : {preferredTurn, -preferredTurn}) {
                    int candidateHeading = wrap(heading + sign * turnDistance, directions());
                    auto candidate = neighbour(body.front(), candidateHeading);
                    if (!(flags(candidate) & 2) && !tailAt(candidate)) {
                        heading = candidateHeading;
                        found = true;
                        break;
                    }
                }
            }
            queuedTurn = 0;
            speed = std::max(.5f, speed * .5f);
            if (!found) {
                die();
            }
            changed = true;
            // A destructible wall on the selected escape route is resolved once too.
            if (phase == Playing) {
                auto escape = neighbour(body.front(), heading);
                if (flags(escape) & 1) {
                    if (!shield) {
                        damage(2);
                    }
                    auto& tileFlags = tiles[level.index(escape)];
                    tileFlags = tileFlags & ~1ull;
                }
            }
        }
        segmentReady = phase == Playing;
        return segmentReady;
    }

    bool advance() {
        if (phase != Playing || body.empty()) {
            return false;
        }
        // Finish the segment already on screen, then apply a buffered turn.
        Cell nextCell = neighbour(body.front(), heading);
        auto nextFlags = flags(nextCell);
        if ((nextFlags & (1ull << 7)) && level.layers == 2) {
            nextCell.coordinateY = 1 - nextCell.coordinateY;
        }
        bool collision = tailAt(nextCell);
        body.insert(body.begin(), nextCell);
        if (body.size() > BodyLimit) {
            body.pop_back();
        }
        steps = steps + 1;
        segmentReady = false;
        if (collision) {
            fraction = 0;
            die();
            return false;
        }
        collect(nextCell);
        path(nextCell);
        if (queuedTurn) {
            heading = wrap(heading + queuedTurn, directions());
            queuedTurn = 0;
        }
        if (progress >= std::max(1, int(level.settings[7]))) {
            phase = Complete;
            score = score + (std::max(0, int(level.settings[1]) - int(elapsed / 1000)) * 10);
        }
        changed = true;
        return true;
    }

    void tick(uint32_t remainingMs, bool fast = false, bool slow = false) {
        if (phase == Dying) {
            tickDeath(remainingMs);
            return;
        }
        if (phase != Playing) {
            return;
        }
        // Bounded 5 ms simulation slices keep results independent of display stalls.
        // Do not discard elapsed time at 100 ms (the previous implementation did).
        while (remainingMs && phase == Playing) {
            if (!prepareSegment()) {
                break;
            }
            uint32_t stepMs = std::min<uint32_t>(remainingMs, 5);
            remainingMs = remainingMs - stepMs;
            elapsed = elapsed + stepMs;
            controlMs = controlMs + stepMs;
            if (shield > 0) {
                shield = std::max(0, shield - int(stepMs));
            }
            while (controlMs >= 50) {
                controlMs = controlMs - 50;
                controlTicks = controlTicks + 1;
                float targetSpeed = baseSpeed();
                auto cellFlags = flags(body.front());
                if (cellFlags & (1ull << 2)) {
                    targetSpeed = std::min(30.f, targetSpeed + 2.5f);
                }
                if (cellFlags & (1ull << 3)) {
                    targetSpeed = targetSpeed * .5f;
                }
                if (fast && boost > 0) {
                    speed = std::min(15.f, speed + .625f);
                    boost = boost - 1;
                } else if (slow && boost > 0) {
                    speed = std::max(.5f, targetSpeed * .5f);
                    boost = std::max(0, boost - 2);
                } else if (speed < targetSpeed) {
                    speed = std::min(targetSpeed, speed + .625f);
                } else {
                    speed = std::max(targetSpeed, speed - (speed - 1.f) / 16.f);
                }
                if ((controlTicks & 7) == 0) {
                    boost = std::min(100, boost + 1);
                }
            }
            float previousFraction = fraction;
            fraction = fraction + (float(stepMs) * speed * .001f);
            int quarters = int(fraction * 4) - int(previousFraction * 4);
            for (int quarterIndex = 0; quarterIndex < quarters; quarterIndex = quarterIndex + 1) {
                if (lengthQuarters < growTo || pendingGrowth > 0) {
                    lengthQuarters = std::min(63, lengthQuarters + 1);
                    if (pendingGrowth > 0) {
                        pendingGrowth = pendingGrowth - 1;
                    }
                }
                if (lengthQuarters >= growTo) {
                    growTo = 0;
                }
            }
            syncEnergy();
            while (fraction >= 1.f && phase == Playing) {
                fraction = fraction - 1.f;
                advance();
            }
        }
        if (phase == Dying && remainingMs) {
            tickDeath(remainingMs);
        }
    }

    // Coordinates are unwrapped around the current head for a seamless toroidal
    // arena, including body segments crossing a map edge.
    Vec3 relative(Cell cell) const {
        Vec3 position = level.point(cell);
        Vec3 headPosition = level.point(body.front());
        float width = float(level.width);
        float depth = level.depth * gridRowHeight(level.hexagonal);
        while (position.coordinateX - headPosition.coordinateX > width * .5f) {
            position.coordinateX = position.coordinateX - width;
        }
        while (position.coordinateX - headPosition.coordinateX < -width * .5f) {
            position.coordinateX = position.coordinateX + width;
        }
        while (position.coordinateZ - headPosition.coordinateZ > depth * .5f) {
            position.coordinateZ = position.coordinateZ - depth;
        }
        while (position.coordinateZ - headPosition.coordinateZ < -depth * .5f) {
            position.coordinateZ = position.coordinateZ + depth;
        }
        position.coordinateY = 0;
        return position;
    }

    Vec3 head() const {
        return relative(body.front()) + direction(heading) * fraction;
    }

    Vec3 behind(float distance) const {
        Vec3 segmentStart = head();
        float width = float(level.width);
        float depth = level.depth * gridRowHeight(level.hexagonal);
        for (auto cell : body) {
            Vec3 segmentEnd = level.point(cell);
            segmentEnd.coordinateY = 0;
            while (segmentEnd.coordinateX - segmentStart.coordinateX > width * .5f) {
                segmentEnd.coordinateX = segmentEnd.coordinateX - width;
            }
            while (segmentEnd.coordinateX - segmentStart.coordinateX < -width * .5f) {
                segmentEnd.coordinateX = segmentEnd.coordinateX + width;
            }
            while (segmentEnd.coordinateZ - segmentStart.coordinateZ > depth * .5f) {
                segmentEnd.coordinateZ = segmentEnd.coordinateZ - depth;
            }
            while (segmentEnd.coordinateZ - segmentStart.coordinateZ < -depth * .5f) {
                segmentEnd.coordinateZ = segmentEnd.coordinateZ + depth;
            }
            float length = sqrtf(dot(segmentEnd - segmentStart, segmentEnd - segmentStart));
            if (length > 1e-6f) {
                if (distance <= length) {
                    return segmentStart + (segmentEnd - segmentStart) * (distance / length);
                }
                distance = distance - length;
            }
            segmentStart = segmentEnd;
        }
        return segmentStart;
    }

    std::vector<uint8_t> save() const {
        std::vector<uint8_t> saveData;
        auto appendUint32 = [&](uint32_t value) {
            for (int byteIndex = 0; byteIndex < 4; byteIndex = byteIndex + 1) {
                saveData.push_back(value >> (8 * byteIndex));
            }
        };
        appendUint32(0x534e5331);
        appendUint32(2);
        char savedLevelName[48]{};
        std::memcpy(savedLevelName, levelName.data(), std::min(size_t(47), levelName.size()));
        saveData.insert(saveData.end(), savedLevelName, savedLevelName + 48);
        // The animation is transient. Keep v2 compatible by checkpointing an
        // interrupted death as Dead; resuming must not decrement another life.
        Phase savedPhase = phase;
        if (savedPhase == Dying) {
            savedPhase = Dead;
        }
        for (uint32_t value :
             {uint32_t(heading), uint32_t(energy), uint32_t(lives), uint32_t(boost),
              uint32_t(shield), uint32_t(multiplier), uint32_t(progress), score, elapsed, steps,
              uint32_t(savedPhase), uint32_t(body.size()), uint32_t(triggers.size()),
              uint32_t(tiles.size())}) {
            appendUint32(value);
        }
        for (uint32_t value : {uint32_t(lengthQuarters), uint32_t(growTo), uint32_t(pendingGrowth),
                               uint32_t(pathStart + 1), controlMs, controlTicks,
                               uint32_t(lroundf(fraction * 1000000)),
                               uint32_t(lroundf(speed * 1000000)), uint32_t(queuedTurn + 1)}) {
            appendUint32(value);
        }
        for (auto cell : body) {
            saveData.push_back(cell.coordinateX);
            saveData.push_back(cell.coordinateY);
            saveData.push_back(cell.coordinateZ);
        }
        for (auto& triggerEntry : triggers) {
            saveData.push_back(triggerEntry.active);
        }
        for (auto tileFlags : tiles) {
            appendUint32(uint32_t(tileFlags));
            appendUint32(uint32_t(tileFlags >> 32));
        }
        appendUint32(crc32(saveData.data(), saveData.size()));
        return saveData;
    }

    bool restore(const Pack& pack, Bytes saveData) {
        if (saveData.byteCount < 116 || saveData.byteCount > 300000 ||
            readLittleEndian32(saveData.bytes) != 0x534e5331 ||
            readLittleEndian32(saveData.bytes + 4) != 2 || !memchr(saveData.bytes + 8, 0, 48) ||
            crc32(saveData.bytes, saveData.byteCount - 4) !=
                readLittleEndian32(saveData.bytes + saveData.byteCount - 4)) {
            return false;
        }
        uint32_t stateFields[14];
        for (int fieldIndex = 0; fieldIndex < 14; fieldIndex = fieldIndex + 1) {
            stateFields[fieldIndex] = readLittleEndian32(saveData.bytes + 56 + 4 * fieldIndex);
        }
        if (stateFields[0] > 5 || stateFields[1] > 100 || stateFields[2] > 99 ||
            stateFields[3] > 100 || stateFields[4] > 10000 || stateFields[5] > 99 ||
            stateFields[6] > 100000 || stateFields[10] > Complete || stateFields[11] < 2 ||
            stateFields[11] > BodyLimit || stateFields[12] > 512 || stateFields[13] > 32768) {
            return false;
        }
        if (148ull + 3ull * stateFields[11] + stateFields[12] + 8ull * stateFields[13] + 4 !=
            saveData.byteCount) {
            return false;
        }
        Engine restoredGame;
        if (!restoredGame.load(pack, (const char*)saveData.bytes + 8)) {
            return false;
        }
        if (stateFields[12] != restoredGame.triggers.size() ||
            stateFields[13] != restoredGame.tiles.size() ||
            stateFields[0] >= uint32_t(restoredGame.directions())) {
            return false;
        }
        restoredGame.heading = stateFields[0];
        restoredGame.energy = stateFields[1];
        restoredGame.lives = stateFields[2];
        restoredGame.boost = stateFields[3];
        restoredGame.shield = stateFields[4];
        restoredGame.multiplier = stateFields[5];
        restoredGame.progress = stateFields[6];
        restoredGame.score = stateFields[7];
        restoredGame.elapsed = stateFields[8];
        restoredGame.steps = stateFields[9];
        restoredGame.phase = Phase(stateFields[10]);
        if (restoredGame.phase == Playing) {
            restoredGame.phase = Paused;
        }
        uint32_t movementFields[9];
        for (int fieldIndex = 0; fieldIndex < 9; fieldIndex = fieldIndex + 1) {
            movementFields[fieldIndex] = readLittleEndian32(saveData.bytes + 112 + fieldIndex * 4);
        }
        if (movementFields[0] < 0 || movementFields[0] > 63 || movementFields[1] > 63 ||
            movementFields[2] > 63 || movementFields[3] > restoredGame.tiles.size() ||
            movementFields[4] >= 50 || movementFields[6] >= 1000000 ||
            movementFields[7] > 30000000 || movementFields[8] > 2) {
            return false;
        }
        restoredGame.lengthQuarters = movementFields[0];
        restoredGame.growTo = movementFields[1];
        restoredGame.pendingGrowth = movementFields[2];
        restoredGame.pathStart = int(movementFields[3]) - 1;
        restoredGame.controlMs = movementFields[4];
        restoredGame.controlTicks = movementFields[5];
        restoredGame.fraction = movementFields[6] * .000001f;
        restoredGame.speed = movementFields[7] * .000001f;
        restoredGame.queuedTurn = int(movementFields[8]) - 1;
        restoredGame.body.clear();
        size_t offset = 148;
        for (uint32_t cellIndex = 0; cellIndex < stateFields[11]; cellIndex = cellIndex + 1) {
            Cell cell{saveData.bytes[offset], saveData.bytes[offset + 1],
                      saveData.bytes[offset + 2]};
            offset = offset + 3;
            if (cell.coordinateX >= restoredGame.level.width ||
                cell.coordinateY >= restoredGame.level.layers ||
                cell.coordinateZ >= restoredGame.level.depth) {
                return false;
            }
            restoredGame.body.push_back(cell);
        }
        for (auto& triggerEntry : restoredGame.triggers) {
            if (saveData.bytes[offset] > 1) {
                return false;
            }
            triggerEntry.active = saveData.bytes[offset];
            offset = offset + 1;
        }
        for (auto& tileFlags : restoredGame.tiles) {
            tileFlags = readLittleEndian32(saveData.bytes + offset) |
                        (uint64_t(readLittleEndian32(saveData.bytes + offset + 4)) << 32);
            offset = offset + 8;
            if (tileFlags >> 37) {
                return false;
            }
        }
        restoredGame.segmentReady = restoredGame.fraction > .00001f;
        *this = std::move(restoredGame);
        changed = true;
        return true;
    }
};
} // namespace snakes
