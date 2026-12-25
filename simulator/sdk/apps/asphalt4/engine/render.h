#pragma once
// Original scene geometry, clipped perspective texture mapping and car instances.
#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <string.h>

namespace asphalt4 {
inline float low(float leftValue, float rightValue) {
    if (leftValue < rightValue) {
        return leftValue;
    } else {
        return rightValue;
    }
}

inline float high(float leftValue, float rightValue) {
    if (leftValue > rightValue) {
        return leftValue;
    } else {
        return rightValue;
    }
}

inline int pixelCeil(float coordinate) {
    int integerPart = int(coordinate);
    return integerPart + (float(integerPart) < coordinate);
}

// Xtensa has multiply/add in hardware, but division is a software call.
// Three Newton refinements give sub-pixel accuracy for finite normal inputs.
inline float reciprocal(float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    uint32_t sign = bits & 0x80000000u;
    bits = 0x7ef311c3u - (bits & 0x7fffffffu);
    float estimate;
    memcpy(&estimate, &bits, 4);
    float magnitude = fabsf(value);
    estimate = estimate * (2 - magnitude * estimate);
    estimate = estimate * (2 - magnitude * estimate);
    estimate = estimate * (2 - magnitude * estimate);
    if (sign) {
        return -estimate;
    } else {
        return estimate;
    }
}

constexpr int screenWidth = 240;
constexpr int screenHeight = 320;

struct Vector3 {
    float coordinateX;
    float coordinateY;
    float coordinateZ;

    Vector3 operator+(Vector3 other) const {
        return {coordinateX + other.coordinateX, coordinateY + other.coordinateY,
                coordinateZ + other.coordinateZ};
    }

    Vector3 operator-(Vector3 other) const {
        return {coordinateX - other.coordinateX, coordinateY - other.coordinateY,
                coordinateZ - other.coordinateZ};
    }

    Vector3 operator*(float scaleFactor) const {
        return {coordinateX * scaleFactor, coordinateY * scaleFactor, coordinateZ * scaleFactor};
    }
};

inline float dotProduct(Vector3 firstVector, Vector3 secondVector) {
    return firstVector.coordinateX * secondVector.coordinateX +
           firstVector.coordinateY * secondVector.coordinateY +
           firstVector.coordinateZ * secondVector.coordinateZ;
}

inline Vector3 normalized(Vector3 vector) {
    float length = sqrtf(dotProduct(vector, vector));
    if (length > 1e-6f) {
        return vector * (1.f / length);
    } else {
        return Vector3{0, 0, 1};
    }
}

struct Texture {
    uint32_t width;
    uint32_t height;
    const uint16_t* pixels;
    const uint8_t* alpha;
    bool twoSided = false;
    uint8_t opacity = 255;
    bool writeDepth = true;
};

struct Face {
    uint32_t vertexIndices[3];
    uint16_t textureIndex;
    uint16_t flags;
    float textureCoordinates[6];
};

struct Group {
    Vector3 center;
    float radius;
    uint32_t first;
    uint32_t count;
    uint32_t section;
    uint32_t kind;
    uint32_t firstVertex;
    uint32_t vertexCount;
};

struct Scene {
    Texture textures[256];
    uint32_t textureCount = 0;
    uint32_t vertexCount = 0;
    uint32_t faceCount = 0;
    uint32_t groupCount = 0;
    uint32_t sectionCount = 0;
    uint32_t sky = 0;
    uint32_t carBase = 0;
    const Vector3* vertices = nullptr;
    const Face* faces = nullptr;
    const Group* groups = nullptr;
    const Vector3* sections = nullptr;
    uint32_t firstCar = 0;
    uint32_t carCount = 0;
    Vector3 carPivot[16]{};
    float carHalfWidth[16]{};
    float carHalfLength[16]{};

    bool load(const uint8_t* data, size_t size) {
        if (size < 36 || memcmp(data, "IFZA4S2\0", 8)) {
            return false;
        }
        uint32_t header[7];
        memcpy(header, data + 8, 28);
        textureCount = header[0];
        vertexCount = header[1];
        faceCount = header[2];
        groupCount = header[3];
        sectionCount = header[4];
        sky = header[5];
        carBase = header[6];
        if (textureCount > 256 || !textureCount || vertexCount > 100000 || faceCount > 200000 ||
            !groupCount || groupCount > 10000 || sectionCount < 2 || sectionCount > 2000 ||
            sky >= textureCount || carBase >= vertexCount) {
            return false;
        }
        size_t byteOffset = 36;
        for (unsigned textureIndex = 0; textureIndex < textureCount;
             textureIndex = textureIndex + 1) {
            if (size - byteOffset < 16) {
                return false;
            }
            uint32_t textureHeader[4];
            memcpy(textureHeader, data + byteOffset, 16);
            byteOffset = byteOffset + 16;
            if (!textureHeader[0] || !textureHeader[1] || textureHeader[0] > 1024 ||
                textureHeader[1] > 1024 ||
                textureHeader[2] != textureHeader[0] * textureHeader[1] ||
                (textureHeader[3] && textureHeader[3] != textureHeader[2])) {
                return false;
            }
            size_t textureBytes = textureHeader[2] * 2 + textureHeader[3];
            if (textureBytes > size - byteOffset) {
                return false;
            }
            const uint8_t* alphaChannel;
            if (textureHeader[3]) {
                alphaChannel = data + byteOffset + textureHeader[2] * 2;
            } else {
                alphaChannel = nullptr;
            }
            textures[textureIndex] = {textureHeader[0], textureHeader[1],
                                      (const uint16_t*)(data + byteOffset), alphaChannel};
            byteOffset = byteOffset + textureBytes;
            byteOffset = (byteOffset + 3) & ~size_t(3);
            if (byteOffset > size) {
                return false;
            }
            textures[textureIndex].twoSided = textureHeader[3] != 0;
            for (unsigned pixelIndex = 0;
                 pixelIndex < textureHeader[2] && !textures[textureIndex].twoSided;
                 pixelIndex = pixelIndex + 1) {
                if (!textures[textureIndex].pixels[pixelIndex]) {
                    textures[textureIndex].twoSided = true;
                }
            }
        }
        size_t geometryBytes = vertexCount * sizeof(Vector3) + faceCount * sizeof(Face) +
                               groupCount * sizeof(Group) + sectionCount * 9 * sizeof(Vector3);
        if (geometryBytes != size - byteOffset) {
            return false;
        }
        vertices = (const Vector3*)(data + byteOffset);
        byteOffset = byteOffset + (vertexCount * sizeof(Vector3));
        faces = (const Face*)(data + byteOffset);
        byteOffset = byteOffset + (faceCount * sizeof(Face));
        groups = (const Group*)(data + byteOffset);
        byteOffset = byteOffset + (groupCount * sizeof(Group));
        sections = (const Vector3*)(data + byteOffset);
        for (unsigned faceIndex = 0; faceIndex < faceCount; faceIndex = faceIndex + 1) {
            const Face& face = faces[faceIndex];
            if (face.textureIndex >= textureCount || face.vertexIndices[0] >= vertexCount ||
                face.vertexIndices[1] >= vertexCount || face.vertexIndices[2] >= vertexCount) {
                return false;
            }
        }
        for (unsigned groupIndex = 0; groupIndex < groupCount; groupIndex = groupIndex + 1) {
            const auto& group = groups[groupIndex];
            if (group.first > faceCount || group.count > faceCount - group.first ||
                group.firstVertex > vertexCount ||
                group.vertexCount > vertexCount - group.firstVertex) {
                return false;
            }
            for (unsigned faceIndex = group.first; faceIndex < group.first + group.count;
                 faceIndex = faceIndex + 1) {
                for (int cornerIndex = 0; cornerIndex < 3; cornerIndex = cornerIndex + 1) {
                    if (faces[faceIndex].vertexIndices[cornerIndex] < group.firstVertex ||
                        faces[faceIndex].vertexIndices[cornerIndex] >=
                            group.firstVertex + group.vertexCount) {
                        return false;
                    }
                }
            }
        }
        firstCar = groupCount;
        carCount = 0;
        for (unsigned groupIndex = 0; groupIndex < groupCount; groupIndex = groupIndex + 1) {
            if (groups[groupIndex].kind == 255 && groups[groupIndex].firstVertex == carBase) {
                firstCar = groupIndex;
                break;
            }
        }
        carCount = groupCount - firstCar;
        if (!carCount || carCount > 16) {
            return false;
        }
        for (unsigned carIndex = 0; carIndex < carCount; carIndex = carIndex + 1) {
            const auto& carGroup = groups[firstCar + carIndex];
            if (carGroup.kind != 255 + carIndex || !carGroup.vertexCount) {
                return false;
            }
            Vector3 minimumBounds = vertices[carGroup.firstVertex];
            Vector3 maximumBounds = minimumBounds;
            for (unsigned vertexIndex = carGroup.firstVertex;
                 vertexIndex < carGroup.firstVertex + carGroup.vertexCount;
                 vertexIndex = vertexIndex + 1) {
                auto vertex = vertices[vertexIndex];
                minimumBounds = {low(minimumBounds.coordinateX, vertex.coordinateX),
                                 low(minimumBounds.coordinateY, vertex.coordinateY),
                                 low(minimumBounds.coordinateZ, vertex.coordinateZ)};
                maximumBounds = {high(maximumBounds.coordinateX, vertex.coordinateX),
                                 high(maximumBounds.coordinateY, vertex.coordinateY),
                                 high(maximumBounds.coordinateZ, vertex.coordinateZ)};
            }
            // Chassis centre, independent of an imported model's local origin.
            carPivot[carIndex] = {(minimumBounds.coordinateX + maximumBounds.coordinateX) * .5f,
                                  minimumBounds.coordinateY +
                                      (maximumBounds.coordinateY - minimumBounds.coordinateY) * .3f,
                                  (minimumBounds.coordinateZ + maximumBounds.coordinateZ) * .5f};
            carHalfWidth[carIndex] = (maximumBounds.coordinateX - minimumBounds.coordinateX) * .5f;
            carHalfLength[carIndex] = (maximumBounds.coordinateZ - minimumBounds.coordinateZ) * .5f;
        }
        return true;
    }
};

static_assert(sizeof(Face) == 40 && sizeof(Group) == 40 && sizeof(Vector3) == 12, "Scene ABI");

struct Clip {
    Vector3 position;
    float textureU;
    float textureV;
};

struct Screen {
    float screenX;
    float screenY;
    float inverseDepth;
    float textureUOverDepth;
    float textureVOverDepth;
};

struct CarView {
    float section = 0;
    float lateral = 0;
    float yaw = 0;
    float lift = 0;
    int model = 0;
    float roll = 0;
    float pitch = 0;
    float wreck = 0;
    float cameraLateral = 0;
    float boostVisual = 0;
    float time = 0;
    int rank = 0;
    int boost = 0;
    float shotBlend = 0;
    float shotSection = 0;
    float shotLateral = 0;
    float shotLift = 0;
    float shotSide = 1;
    float shotProgress = 0;
    float drift = 0;
    int shotCar = 0;
    bool visible = true;
    bool flying = false;
    Vector3 position{};
    Vector3 flightFront{};
    Vector3 flightSide{};
    bool manualCamera = false;
    Vector3 cameraFront{};
    float cameraHeight = 0;
    float cameraOffset = 0;
};

struct SmokeParticle {
    Vector3 position{};
    Vector3 velocity{};
    float age = 0;
    float life = 0;
    float radius = 0;
    float phase = 0;
};

struct PickupView {
    float section = 0;
    float lateral = 0;
    float time = 0;
    int kind = 0;
};

struct RankLabel {
    int screenX = 0;
    int screenY = 0;
    int rank = 0;
    int height = 20;
};

inline void roadPose(const Scene& sceneData, float section, float lateral, Vector3& car,
                     Vector3& roadDirection, Vector3& side) {
    while (section < 0) {
        section = section + sceneData.sectionCount;
    }
    while (section >= sceneData.sectionCount) {
        section = section - sceneData.sectionCount;
    }
    int sectionIndex = int(section);
    float fraction = section - sectionIndex;
    const Vector3* currentSection = sceneData.sections + sectionIndex * 9;
    const Vector3* nextSection =
        sceneData.sections + ((sectionIndex + 1) % sceneData.sectionCount) * 9;
    const Vector3* before =
        sceneData.sections +
        ((sectionIndex + sceneData.sectionCount - 1) % sceneData.sectionCount) * 9;
    const Vector3* after = sceneData.sections + ((sectionIndex + 2) % sceneData.sectionCount) * 9;
    car = currentSection[4] * (1 - fraction) + nextSection[4] * fraction;
    roadDirection = normalized(normalized(nextSection[4] - before[4]) * (1 - fraction) +
                               normalized(after[4] - currentSection[4]) * fraction);
    Vector3 across = (currentSection[6] - currentSection[2]) * (1 - fraction) +
                     (nextSection[6] - nextSection[2]) * fraction;
    // A curved segment's raw width vector is not necessarily perpendicular to its
    // interpolated tangent. Use a rigid horizontal frame, retaining lane ordering.
    roadDirection = normalized({roadDirection.coordinateX, 0, roadDirection.coordinateZ});
    side = {roadDirection.coordinateZ, 0, -roadDirection.coordinateX};
    if (dotProduct(side, across) < 0) {
        side = side * -1;
    }
    car = car + side * lateral;
}

// One rigid transform for mesh, exhaust and tyres. Yaw never translates its pivot.
struct CarPose {
    Vector3 origin;
    Vector3 front;
    Vector3 side;
    Vector3 pivot;
    float rollSine;
    float rollCosine;
    float pitchSine;
    float pitchCosine;

    CarPose(const Scene& sceneData, const CarView& carView) {
        Vector3 roadForward;
        Vector3 roadSide;
        roadPose(sceneData, carView.section, carView.lateral, origin, roadForward, roadSide);
        unsigned model;
        if (carView.model >= 0 && carView.model < int(sceneData.carCount)) {
            model = carView.model;
        } else {
            model = 0;
        }
        pivot = sceneData.carPivot[model];
        float yawSine = sinf(carView.yaw);
        float yawCosine = cosf(carView.yaw);
        front = roadForward * yawCosine + roadSide * yawSine;
        side = roadSide * yawCosine - roadForward * yawSine;
        if (carView.flying) {
            origin = carView.position;
            front = carView.flightFront;
            side = carView.flightSide;
        }
        rollSine = sinf(carView.roll);
        rollCosine = cosf(carView.roll);
        pitchSine = sinf(carView.pitch);
        pitchCosine = cosf(carView.pitch);
        float groundLift;
        if (carView.flying) {
            groundLift = 0;
        } else {
            groundLift = carView.lift;
        }
        origin.coordinateY = origin.coordinateY + (4 + groundLift + pivot.coordinateY);
    }

    Vector3 point(Vector3 vertex) const {
        vertex = vertex - pivot;
        float localX = vertex.coordinateX * rollCosine - vertex.coordinateY * rollSine;
        float localY = vertex.coordinateX * rollSine + vertex.coordinateY * rollCosine;
        float localZ = vertex.coordinateZ * pitchCosine - localY * pitchSine;
        localY = localY * pitchCosine + vertex.coordinateZ * pitchSine;
        return origin + side * localX + Vector3{0, localY, 0} - front * localZ;
    }
};

struct Renderer {
    uint16_t* pixels;
    uint16_t* depth;
    Vector3* transformed;
    Vector3 eye;
    Vector3 right;
    Vector3 cameraUp;
    Vector3 forward;
    float focal = 260;
    float projectionCenterY = 130;
    unsigned triangles = 0;
    unsigned spans = 0;
    int width = screenWidth;
    int height = screenHeight;
    bool compositeDepth = false;
    unsigned worldDepthCount = 0;
    uint16_t depthColumns[screenWidth]{};
    uint16_t depthRowOffsets[screenHeight]{};
    int carX = 0;
    int carY = 0;
    int carWidth = 0;
    int carHeight = 0;

    Renderer(uint16_t* pixelBuffer, uint16_t* depthBuffer, Vector3* vertexBuffer,
             int viewportWidth = screenWidth, int viewportHeight = screenHeight)
        : pixels(pixelBuffer), depth(depthBuffer), transformed(vertexBuffer), width(viewportWidth),
          height(viewportHeight) {
        focal = 260.f * viewportWidth / screenWidth;
        projectionCenterY = 130.f * viewportHeight / screenHeight;
    }

    uint16_t depthAt(int pixelX, int pixelY) const {
        if (!compositeDepth) {
            return depth[pixelY * width + pixelX];
        }
        uint16_t depthValue = depth[depthRowOffsets[pixelY] + depthColumns[pixelX]];
        if (pixelX >= carX && pixelX < carX + carWidth && pixelY >= carY &&
            pixelY < carY + carHeight) {
            uint16_t carDepth = depth[worldDepthCount + (pixelY - carY) * carWidth + pixelX - carX];
            if (carDepth > depthValue) {
                depthValue = carDepth;
            }
        }
        return depthValue;
    }

    void setDepth(int pixelX, int pixelY, uint16_t depthValue) {
        if (!compositeDepth) {
            depth[pixelY * width + pixelX] = depthValue;
        } else if (pixelX >= carX && pixelX < carX + carWidth && pixelY >= carY &&
                   pixelY < carY + carHeight) {
            depth[worldDepthCount + (pixelY - carY) * carWidth + pixelX - carX] = depthValue;
        }
    }

    Vector3 view(Vector3 worldPosition) {
        worldPosition = worldPosition - eye;
        return {dotProduct(worldPosition, right), dotProduct(worldPosition, cameraUp),
                dotProduct(worldPosition, forward)};
    }

    void camera(Vector3 cameraPosition, Vector3 direction, float pitch) {
        eye = cameraPosition;
        direction = normalized({direction.coordinateX, 0, direction.coordinateZ});
        right = {direction.coordinateZ, 0, -direction.coordinateX};
        forward = direction * cosf(pitch) + Vector3{0, -sinf(pitch), 0};
        cameraUp = direction * sinf(pitch) + Vector3{0, cosf(pitch), 0};
    }

    static int wrap(int coordinate, int dimension) {
        coordinate = coordinate % dimension;
        if (coordinate < 0) {
            return coordinate + dimension;
        } else {
            return coordinate;
        }
    }

    void sky(const Texture& panorama, float heading) {
        // A viewport into the original panorama, never its entire width squeezed
        // into each frame. Pitch moves the horizon with the rest of the 3D world.
        int start = int(heading * (panorama.width / (6.283185307f)));
        uint16_t sourceColumns[screenWidth];
        for (int column = 0; column < width; column = column + 1) {
            sourceColumns[column] =
                wrap(start + (column - width / 2) * screenWidth / width, panorama.width);
        }
        float horizon =
            projectionCenterY + forward.coordinateY * focal /
                                    high(.01f, sqrtf(forward.coordinateX * forward.coordinateX +
                                                     forward.coordinateZ * forward.coordinateZ));
        int previous = -1;
        for (int row = 0; row < height; row = row + 1) {
            // Native camera-3 capture matches the unscaled panorama at source y-47.
            int textureRow = int((row - horizon) * screenHeight / height + 57);
            if (textureRow < 0) {
                textureRow = 0;
            }
            if (textureRow >= int(panorama.height)) {
                textureRow = panorama.height - 1;
            }
            if (textureRow == previous) {
                memcpy(pixels + row * width, pixels + (row - 1) * width, width * 2);
            } else {
                for (int column = 0; column < width; column = column + 1) {
                    pixels[row * width + column] =
                        panorama.pixels[textureRow * panorama.width + sourceColumns[column]];
                }
            }
            previous = textureRow;
        }
        memset(depth, 0, width * height * 2);
        spans = 0;
        triangles = 0;
    }

    template <bool Composite> uint16_t readDepth(int pixelX, int pixelY) const {
        if constexpr (Composite) {
            return depthAt(pixelX, pixelY);
        } else {
            return depth[pixelY * width + pixelX];
        }
    }

    template <bool Composite> void writeDepth(int pixelX, int pixelY, uint16_t depthValue) {
        if constexpr (Composite) {
            setDepth(pixelX, pixelY, depthValue);
        } else {
            depth[pixelY * width + pixelX] = depthValue;
        }
    }

    template <bool Composite>
    void rasterizeTriangle(Screen firstVertex, Screen secondVertex, Screen thirdVertex,
                           const Texture& texture, bool cull) {
        float signedArea = (secondVertex.screenX - firstVertex.screenX) *
                               (thirdVertex.screenY - firstVertex.screenY) -
                           (thirdVertex.screenX - firstVertex.screenX) *
                               (secondVertex.screenY - firstVertex.screenY);
        if (fabsf(signedArea) < .01f || (cull && signedArea < 0)) {
            return;
        }
        float minimumY = low(firstVertex.screenY, low(secondVertex.screenY, thirdVertex.screenY));
        float maximumY = high(firstVertex.screenY, high(secondVertex.screenY, thirdVertex.screenY));
        int firstRow = pixelCeil(minimumY - .5f);
        int endRow = pixelCeil(maximumY - .5f);
        if (firstRow < 0) {
            firstRow = 0;
        }
        if (endRow > height) {
            endRow = height;
        }
        if (firstRow >= endRow) {
            return;
        }
        float inverseArea = reciprocal(signedArea);
        float depthGradientX = ((secondVertex.inverseDepth - firstVertex.inverseDepth) *
                                    (thirdVertex.screenY - firstVertex.screenY) -
                                (thirdVertex.inverseDepth - firstVertex.inverseDepth) *
                                    (secondVertex.screenY - firstVertex.screenY)) *
                               inverseArea;
        float depthGradientY = ((thirdVertex.inverseDepth - firstVertex.inverseDepth) *
                                    (secondVertex.screenX - firstVertex.screenX) -
                                (secondVertex.inverseDepth - firstVertex.inverseDepth) *
                                    (thirdVertex.screenX - firstVertex.screenX)) *
                               inverseArea;
        float textureUGradientX =
            ((secondVertex.textureUOverDepth - firstVertex.textureUOverDepth) *
                 (thirdVertex.screenY - firstVertex.screenY) -
             (thirdVertex.textureUOverDepth - firstVertex.textureUOverDepth) *
                 (secondVertex.screenY - firstVertex.screenY)) *
            inverseArea;
        float textureUGradientY =
            ((thirdVertex.textureUOverDepth - firstVertex.textureUOverDepth) *
                 (secondVertex.screenX - firstVertex.screenX) -
             (secondVertex.textureUOverDepth - firstVertex.textureUOverDepth) *
                 (thirdVertex.screenX - firstVertex.screenX)) *
            inverseArea;
        float textureVGradientX =
            ((secondVertex.textureVOverDepth - firstVertex.textureVOverDepth) *
                 (thirdVertex.screenY - firstVertex.screenY) -
             (thirdVertex.textureVOverDepth - firstVertex.textureVOverDepth) *
                 (secondVertex.screenY - firstVertex.screenY)) *
            inverseArea;
        float textureVGradientY =
            ((thirdVertex.textureVOverDepth - firstVertex.textureVOverDepth) *
                 (secondVertex.screenX - firstVertex.screenX) -
             (secondVertex.textureVOverDepth - firstVertex.textureVOverDepth) *
                 (thirdVertex.screenX - firstVertex.screenX)) *
            inverseArea;
        Screen vertices[3] = {firstVertex, secondVertex, thirdVertex};
        float slopes[3];
        for (int edgeIndex = 0; edgeIndex < 3; edgeIndex = edgeIndex + 1) {
            auto startVertex = vertices[edgeIndex];
            auto endVertex = vertices[(edgeIndex + 1) % 3];
            if (startVertex.screenY == endVertex.screenY) {
                slopes[edgeIndex] = 0;
            } else {
                slopes[edgeIndex] = (endVertex.screenX - startVertex.screenX) *
                                    reciprocal(endVertex.screenY - startVertex.screenY);
            }
        }
        triangles = triangles + 1;
        for (int row = firstRow; row < endRow; row = row + 1) {
            float sampleY = row + .5f;
            float intersections[3];
            int intersectionCount = 0;
            for (int edgeIndex = 0; edgeIndex < 3; edgeIndex = edgeIndex + 1) {
                const Screen& startVertex = vertices[edgeIndex];
                const Screen& endVertex = vertices[(edgeIndex + 1) % 3];
                if ((startVertex.screenY <= sampleY && endVertex.screenY > sampleY) ||
                    (endVertex.screenY <= sampleY && startVertex.screenY > sampleY)) {
                    intersections[intersectionCount] =
                        startVertex.screenX + (sampleY - startVertex.screenY) * slopes[edgeIndex];
                    intersectionCount = intersectionCount + 1;
                }
            }
            if (intersectionCount < 2) {
                continue;
            }
            int firstColumn = pixelCeil(low(intersections[0], intersections[1]) - .5f);
            int endColumn = pixelCeil(high(intersections[0], intersections[1]) - .5f);
            if (firstColumn < 0) {
                firstColumn = 0;
            }
            if (endColumn > width) {
                endColumn = width;
            }
            if (firstColumn >= endColumn) {
                continue;
            }
            float offsetX = firstColumn + .5f - firstVertex.screenX;
            float offsetY = sampleY - firstVertex.screenY;
            float inverseDepth =
                firstVertex.inverseDepth + depthGradientX * offsetX + depthGradientY * offsetY;
            float textureUOverDepth = firstVertex.textureUOverDepth + textureUGradientX * offsetX +
                                      textureUGradientY * offsetY;
            float textureVOverDepth = firstVertex.textureVOverDepth + textureVGradientX * offsetX +
                                      textureVGradientY * offsetY;
            // Longer spans only where perspective changes <5%; retain short spans near
            // the camera so road lines and textures do not bend during motion.
            int spanLimit;
            if (fabsf(depthGradientX) * 16 < inverseDepth * .05f) {
                spanLimit = 16;
            } else {
                spanLimit = 8;
            }
            for (int column = firstColumn; column < endColumn;) {
                int count = endColumn - column;
                if (count > spanLimit) {
                    count = spanLimit;
                }
                float endInverseDepth = inverseDepth + depthGradientX * count;
                if (inverseDepth <= 0 || endInverseDepth <= 0) {
                    break;
                }
                float nearest =
                    high(inverseDepth, inverseDepth + depthGradientX * (count - 1)) * 524288.f;
                uint16_t nearestZ = uint16_t(low(65535.f, nearest));
                bool hidden = true;
                for (int sampleIndex = 0; sampleIndex < count; sampleIndex = sampleIndex + 1) {
                    if (readDepth<Composite>(column + sampleIndex, row) < nearestZ) {
                        hidden = false;
                        break;
                    }
                }
                if (hidden) {
                    column = column + count;
                    inverseDepth = endInverseDepth;
                    textureUOverDepth = textureUOverDepth + (textureUGradientX * count);
                    textureVOverDepth = textureVOverDepth + (textureVGradientX * count);
                    continue;
                }
                float startDepth = reciprocal(inverseDepth);
                float reciprocalEnd = reciprocal(endInverseDepth);
                int fixedU = int(textureUOverDepth * startDepth * 65536);
                int fixedV = int(textureVOverDepth * startDepth * 65536);
                static const float inverseSpanLengths[] = {
                    0,       1,   .5f,      1.f / 3,  .25f,     .2f,      1.f / 6,  1.f / 7, .125f,
                    1.f / 9, .1f, 1.f / 11, 1.f / 12, 1.f / 13, 1.f / 14, 1.f / 15, .0625f};
                int textureStepU =
                    int(((textureUOverDepth + textureUGradientX * count) * reciprocalEnd * 65536 -
                         fixedU) *
                        inverseSpanLengths[count]);
                int textureStepV =
                    int(((textureVOverDepth + textureVGradientX * count) * reciprocalEnd * 65536 -
                         fixedV) *
                        inverseSpanLengths[count]);
                int fixedDepth = int(inverseDepth * 524288.f * 256);
                int depthStep = int(depthGradientX * 524288.f * 256);
                for (int sampleIndex = 0; sampleIndex < count; sampleIndex = sampleIndex + 1) {
                    const int currentColumn = column;
                    const int currentU = fixedU;
                    const int currentV = fixedV;
                    const int currentDepth = fixedDepth;
                    // Advance the span even if depth or transparency rejects this pixel.
                    column = column + 1;
                    fixedU = fixedU + textureStepU;
                    fixedV = fixedV + textureStepV;
                    fixedDepth = fixedDepth + depthStep;

                    int pixelIndex = row * width + currentColumn;
                    int scaledDepth = currentDepth >> 8;
                    int clampedDepth;
                    if (scaledDepth > 65535) {
                        clampedDepth = 65535;
                    } else if (scaledDepth < 0) {
                        clampedDepth = 0;
                    } else {
                        clampedDepth = scaledDepth;
                    }
                    uint16_t depthValue = uint16_t(clampedDepth);
                    if (depthValue <= readDepth<Composite>(currentColumn, row)) {
                        continue;
                    }
                    int textureColumn;
                    if (texture.width & (texture.width - 1)) {
                        textureColumn = wrap(currentU >> 16, texture.width);
                    } else {
                        textureColumn = (currentU >> 16) & (texture.width - 1);
                    }
                    int textureRow;
                    if (texture.height & (texture.height - 1)) {
                        textureRow = wrap(currentV >> 16, texture.height);
                    } else {
                        textureRow = (currentV >> 16) & (texture.height - 1);
                    }
                    unsigned textureIndex = textureRow * texture.width + textureColumn;
                    uint16_t color = texture.pixels[textureIndex];
                    if (!color) {
                        continue;
                    }
                    if (texture.alpha && texture.alpha[textureIndex] < 128) {
                        continue;
                    }
                    if (texture.opacity < 255) {
                        unsigned opacity = texture.opacity;
                        unsigned backgroundWeight = 255 - opacity;
                        uint16_t backgroundColor = pixels[pixelIndex];
                        unsigned red =
                            ((color >> 11) * opacity + (backgroundColor >> 11) * backgroundWeight) /
                            255;
                        unsigned green = (((color >> 5) & 63) * opacity +
                                          ((backgroundColor >> 5) & 63) * backgroundWeight) /
                                         255;
                        unsigned blue =
                            ((color & 31) * opacity + (backgroundColor & 31) * backgroundWeight) /
                            255;
                        color = uint16_t((red << 11) | (green << 5) | blue);
                    }
                    pixels[pixelIndex] = color;
                    if (texture.writeDepth) {
                        writeDepth<Composite>(currentColumn, row, depthValue);
                    }
                }
                inverseDepth = endInverseDepth;
                textureUOverDepth = textureUOverDepth + (textureUGradientX * count);
                textureVOverDepth = textureVOverDepth + (textureVGradientX * count);
                spans = spans + 1;
            }
        }
    }

    void raster(Screen firstVertex, Screen secondVertex, Screen thirdVertex, const Texture& texture,
                bool cull = false) {
        if (compositeDepth) {
            rasterizeTriangle<true>(firstVertex, secondVertex, thirdVertex, texture, cull);
        } else {
            rasterizeTriangle<false>(firstVertex, secondVertex, thirdVertex, texture, cull);
        }
    }

    void triangle(Clip firstVertex, Clip secondVertex, Clip thirdVertex, const Texture& texture,
                  bool cull = false) {
        if (firstVertex.position.coordinateZ >= 8 && secondVertex.position.coordinateZ >= 8 &&
            thirdVertex.position.coordinateZ >= 8) {
            float firstInverseDepth = reciprocal(firstVertex.position.coordinateZ);
            float secondInverseDepth = reciprocal(secondVertex.position.coordinateZ);
            float thirdInverseDepth = reciprocal(thirdVertex.position.coordinateZ);
            raster(
                {width * .5f + firstVertex.position.coordinateX * firstInverseDepth * focal,
                 projectionCenterY - firstVertex.position.coordinateY * firstInverseDepth * focal,
                 firstInverseDepth, firstVertex.textureU * firstInverseDepth,
                 firstVertex.textureV * firstInverseDepth},
                {width * .5f + secondVertex.position.coordinateX * secondInverseDepth * focal,
                 projectionCenterY - secondVertex.position.coordinateY * secondInverseDepth * focal,
                 secondInverseDepth, secondVertex.textureU * secondInverseDepth,
                 secondVertex.textureV * secondInverseDepth},
                {width * .5f + thirdVertex.position.coordinateX * thirdInverseDepth * focal,
                 projectionCenterY - thirdVertex.position.coordinateY * thirdInverseDepth * focal,
                 thirdInverseDepth, thirdVertex.textureU * thirdInverseDepth,
                 thirdVertex.textureV * thirdInverseDepth},
                texture, cull);
            return;
        }
        Clip inputVertices[3] = {firstVertex, secondVertex, thirdVertex};
        Clip clippedVertices[4];
        int clippedCount = 0;
        constexpr float near = 8;
        for (int edgeIndex = 0; edgeIndex < 3; edgeIndex = edgeIndex + 1) {
            Clip edgeStart = inputVertices[edgeIndex];
            Clip edgeEnd = inputVertices[(edgeIndex + 1) % 3];
            bool startInside = edgeStart.position.coordinateZ >= near;
            bool endInside = edgeEnd.position.coordinateZ >= near;
            if (startInside) {
                clippedVertices[clippedCount] = edgeStart;
                clippedCount = clippedCount + 1;
            }
            if (startInside != endInside) {
                float intersectFraction =
                    (near - edgeStart.position.coordinateZ) /
                    (edgeEnd.position.coordinateZ - edgeStart.position.coordinateZ);
                clippedVertices[clippedCount] = {
                    edgeStart.position +
                        (edgeEnd.position - edgeStart.position) * intersectFraction,
                    edgeStart.textureU +
                        (edgeEnd.textureU - edgeStart.textureU) * intersectFraction,
                    edgeStart.textureV +
                        (edgeEnd.textureV - edgeStart.textureV) * intersectFraction};
                clippedCount = clippedCount + 1;
            }
        }
        if (clippedCount < 3) {
            return;
        }
        Screen screenVertices[4];
        for (int vertexIndex = 0; vertexIndex < clippedCount; vertexIndex = vertexIndex + 1) {
            auto clippedVertex = clippedVertices[vertexIndex];
            float inverseDepth = reciprocal(clippedVertex.position.coordinateZ);
            screenVertices[vertexIndex] = {
                width * .5f + clippedVertex.position.coordinateX * inverseDepth * focal,
                projectionCenterY - clippedVertex.position.coordinateY * inverseDepth * focal,
                inverseDepth, clippedVertex.textureU * inverseDepth,
                clippedVertex.textureV * inverseDepth};
        }
        for (int triangleIndex = 1; triangleIndex < clippedCount - 1;
             triangleIndex = triangleIndex + 1) {
            raster(screenVertices[0], screenVertices[triangleIndex],
                   screenVertices[triangleIndex + 1], texture, cull);
        }
    }

    void car(const Scene& sceneData, const CarView& carView) {
        if (!carView.visible) {
            return;
        }
        unsigned model;
        if (carView.model >= 0 && carView.model < int(sceneData.carCount)) {
            model = carView.model;
        } else {
            model = 0;
        }
        const Group& carGroup = sceneData.groups[sceneData.firstCar + model];
        CarPose pose(sceneData, carView);
        for (unsigned vertexIndex = carGroup.firstVertex;
             vertexIndex < carGroup.firstVertex + carGroup.vertexCount;
             vertexIndex = vertexIndex + 1) {
            transformed[vertexIndex] = view(pose.point(sceneData.vertices[vertexIndex]));
        }
        if (compositeDepth) {
            float minimumX = screenWidth;
            float minimumY = screenHeight;
            float maximumX = 0;
            float maximumY = 0;
            for (unsigned vertexIndex = carGroup.firstVertex;
                 vertexIndex < carGroup.firstVertex + carGroup.vertexCount;
                 vertexIndex = vertexIndex + 1) {
                auto vertex = transformed[vertexIndex];
                if (vertex.coordinateZ <= 8) {
                    continue;
                }
                float projectionScale = focal * reciprocal(vertex.coordinateZ);
                float screenX = width * .5f + vertex.coordinateX * projectionScale;
                float screenY = projectionCenterY - vertex.coordinateY * projectionScale;
                minimumX = low(minimumX, screenX);
                maximumX = high(maximumX, screenX);
                minimumY = low(minimumY, screenY);
                maximumY = high(maximumY, screenY);
            }
            carX = int(high(0, minimumX - 2));
            carY = int(high(0, minimumY - 2));
            carWidth = int(low(screenWidth, ceilf(maximumX + 2))) - carX;
            carHeight = int(low(screenHeight, ceilf(maximumY + 2))) - carY;
            if (carWidth < 0 || carHeight < 0 ||
                unsigned(carWidth * carHeight) > screenWidth * screenHeight - worldDepthCount) {
                carHeight = 0;
                carWidth = 0;
                return;
            }
            memset(depth + worldDepthCount, 0, carWidth * carHeight * 2);
        }
        group(sceneData, carGroup, true);
    }

    void drawRace(const Scene& sceneData, const CarView* cars, int count, bool fullPlayer = false) {
        float section = cars[0].section;
        while (section < 0) {
            section = section + sceneData.sectionCount;
        }
        while (section >= sceneData.sectionCount) {
            section = section - sceneData.sectionCount;
        }
        int sectionIndex = int(section);
        Vector3 playerPosition;
        Vector3 roadDirection;
        Vector3 side;
        roadPose(sceneData, section, cars[0].cameraLateral, playerPosition, roadDirection, side);
        if (cars[0].flying) {
            playerPosition = cars[0].position;
        }
        if (cars[0].manualCamera) {
            roadDirection = cars[0].cameraFront;
            playerPosition.coordinateY = cars[0].cameraHeight;
            playerPosition =
                playerPosition + Vector3{roadDirection.coordinateZ, 0, -roadDirection.coordinateX} *
                                     cars[0].cameraOffset;
        }
        focal = focal * (1 - .055f * cars[0].boostVisual);
        Vector3 eye =
            playerPosition - roadDirection * (330 + 12 * cars[0].boostVisual) + Vector3{0, 200, 0};
        Vector3 look = roadDirection * cosf(.10f) + Vector3{0, -sinf(.10f), 0};
        const auto& shot = cars[0];
        if (shot.shotBlend > 0) {
            Vector3 victim;
            Vector3 victimForward;
            Vector3 victimSide;
            roadPose(sceneData, shot.shotSection, shot.shotLateral, victim, victimForward,
                     victimSide);
            float orbit = shot.shotProgress * .9f;
            Vector3 cinematicEye = victim - victimForward * (300 * cosf(orbit)) +
                                   victimSide * (shot.shotSide * (210 + 150 * sinf(orbit))) +
                                   Vector3{0, 145 + shot.shotLift * .35f, 0};
            Vector3 aim = victim + Vector3{0, 35 + shot.shotLift * .6f, 0};
            Vector3 cinematicLook = normalized(aim - cinematicEye);
            eye = eye * (1 - shot.shotBlend) + cinematicEye * shot.shotBlend;
            look = normalized(look * (1 - shot.shotBlend) + cinematicLook * shot.shotBlend);
        }
        camera(eye, look,
               atan2f(-look.coordinateY, sqrtf(look.coordinateX * look.coordinateX +
                                               look.coordinateZ * look.coordinateZ)));
        sky(sceneData.textures[sceneData.sky], atan2f(look.coordinateX, look.coordinateZ));
        for (int carIndex = 0; carIndex < count; carIndex = carIndex + 1) {
            const auto& carView = cars[carIndex];
            Vector3 carPosition;
            Vector3 carForward;
            Vector3 carSide;
            roadPose(sceneData, carView.section, carView.lateral, carPosition, carForward, carSide);
            Vector3 cameraSpacePosition = view(carPosition);
            if (carIndex &&
                (cameraSpacePosition.coordinateZ < 0 || cameraSpacePosition.coordinateZ > 12000 ||
                 fabsf(cameraSpacePosition.coordinateX) >
                     cameraSpacePosition.coordinateZ * .7f + 200)) {
                continue;
            }
            int detailed;
            if (cars[0].shotBlend > 0) {
                detailed = cars[0].shotCar;
            } else {
                detailed = 0;
            }
            if (carIndex != detailed || !fullPlayer) {
                car(sceneData, carView);
            }
        }

        struct Visible {
            float nearDepth;
            unsigned group;
        };

        Visible visible[256];
        int visibleCount = 0;
        auto drawGroup = [&](unsigned groupIndex) {
            const Group& sceneGroup = sceneData.groups[groupIndex];
            for (unsigned vertexIndex = sceneGroup.firstVertex;
                 vertexIndex < sceneGroup.firstVertex + sceneGroup.vertexCount;
                 vertexIndex = vertexIndex + 1) {
                transformed[vertexIndex] = view(sceneData.vertices[vertexIndex]);
            }
            group(sceneData, sceneGroup, false);
        };
        for (unsigned groupIndex = 0; groupIndex < sceneData.firstCar;
             groupIndex = groupIndex + 1) {
            const Group& sceneGroup = sceneData.groups[groupIndex];
            Vector3 center = view(sceneGroup.center);
            if (center.coordinateZ + sceneGroup.radius < 8 ||
                center.coordinateZ - sceneGroup.radius > 15000 ||
                fabsf(center.coordinateX) - sceneGroup.radius > center.coordinateZ * .7f) {
                continue;
            }
            int delta = int(sceneGroup.section) - sectionIndex;
            while (delta < 0) {
                delta = delta + sceneData.sectionCount;
            }
            // Road strips use track locality. Buildings belong to world space: a bend
            // may expose buildings tagged to a distant section across the city.
            if (sceneGroup.kind == 0 && delta > 24 && delta < int(sceneData.sectionCount) - 4) {
                continue;
            }
            if (visibleCount == 256) {
                drawGroup(groupIndex);
                continue;
            }
            float nearDepth = center.coordinateZ - sceneGroup.radius;
            int insertionIndex = visibleCount;
            visibleCount = visibleCount + 1;
            while (insertionIndex > 0 && visible[insertionIndex - 1].nearDepth > nearDepth) {
                visible[insertionIndex] = visible[insertionIndex - 1];
                insertionIndex = insertionIndex - 1;
            }
            visible[insertionIndex] = {nearDepth, groupIndex};
        }
        for (int visibleIndex = 0; visibleIndex < visibleCount; visibleIndex = visibleIndex + 1) {
            drawGroup(visible[visibleIndex].group);
        }
    }

    // Render scenery at the chosen scale, but the actual player mesh always at LCD
    // resolution. The same z-buffer prevents drawing through world geometry.
    void promote() {
        if (width == screenWidth && height == screenHeight) {
            return;
        }
        int originalWidth = width;
        int originalHeight = height;
        scaleBuffers(false);
        compositeDepth = true;
        worldDepthCount = originalWidth * originalHeight;
        for (int column = 0; column < screenWidth; column = column + 1) {
            depthColumns[column] = column * originalWidth / screenWidth;
        }
        for (int row = 0; row < screenHeight; row = row + 1) {
            depthRowOffsets[row] = (row * originalHeight / screenHeight) * originalWidth;
        }
        focal = focal * (float(screenWidth) / originalWidth);
        projectionCenterY = projectionCenterY * (float(screenHeight) / originalHeight);
        width = screenWidth;
        height = screenHeight;
    }

    bool project(Vector3 point, float& screenX, float& screenY, float& depthValue) {
        Vector3 cameraPoint = view(point);
        depthValue = cameraPoint.coordinateZ;
        if (depthValue <= 12) {
            return false;
        }
        float inverseDepth = reciprocal(depthValue);
        screenX = width * .5f + cameraPoint.coordinateX * inverseDepth * focal;
        screenY = projectionCenterY - cameraPoint.coordinateY * inverseDepth * focal;
        return screenX >= -50 && screenX < width + 50 && screenY >= -80 && screenY < height + 80;
    }

    void billboard(const Texture& texture, Vector3 worldPosition, float worldWidth,
                   float worldHeight, unsigned opacity = 255, bool additive = false,
                   uint16_t tint = 0) {
        float screenX;
        float screenY;
        float cameraDepth;
        if (!project(worldPosition, screenX, screenY, cameraDepth)) {
            return;
        }
        float projectionScale = focal * reciprocal(cameraDepth);
        int spriteWidth = int(worldWidth * projectionScale);
        int spriteHeight = int(worldHeight * projectionScale);
        if (spriteWidth < 1 || spriteHeight < 1 || spriteWidth > 2048 || spriteHeight > 2048) {
            return;
        }
        int left = int(screenX) - spriteWidth / 2;
        int top = int(screenY) - spriteHeight / 2;
        uint16_t spriteDepth = uint16_t(low(65535, 524288 * reciprocal(cameraDepth)));
        for (int row = int(high(0, top)); row < int(low(height, top + spriteHeight));
             row = row + 1) {
            for (int column = int(high(0, left)); column < int(low(width, left + spriteWidth));
                 column = column + 1) {
                int pixelIndex = row * width + column;
                if (depthAt(column, row) > spriteDepth + 2) {
                    continue;
                }
                unsigned textureIndex =
                    ((row - top) * texture.height / spriteHeight) * texture.width +
                    (column - left) * texture.width / spriteWidth;
                uint16_t color = texture.pixels[textureIndex];
                if (!color) {
                    continue;
                }
                int pixelAlpha;
                if (texture.alpha) {
                    pixelAlpha = texture.alpha[textureIndex];
                } else {
                    pixelAlpha = 255;
                }
                unsigned opacityWeight = pixelAlpha * opacity / 255;
                if (!opacityWeight) {
                    continue;
                }
                unsigned red = color >> 11;
                unsigned green = (color >> 5) & 63;
                unsigned blue = color & 31;
                uint16_t background = pixels[pixelIndex];
                if (tint) {
                    unsigned luminance = unsigned(high(red * 2, high(green, blue * 2)));
                    red = (tint >> 11) * luminance / 63;
                    green = ((tint >> 5) & 63) * luminance / 63;
                    blue = (tint & 31) * luminance / 63;
                }
                if (additive) {
                    red = unsigned(low(31, (background >> 11) + red * opacityWeight / 255));
                    green =
                        unsigned(low(63, ((background >> 5) & 63) + green * opacityWeight / 255));
                    blue = unsigned(low(31, (background & 31) + blue * opacityWeight / 255));
                } else {
                    red = (red * opacityWeight + (background >> 11) * (255 - opacityWeight)) / 255;
                    green =
                        (green * opacityWeight + ((background >> 5) & 63) * (255 - opacityWeight)) /
                        255;
                    blue = (blue * opacityWeight + (background & 31) * (255 - opacityWeight)) / 255;
                }
                pixels[pixelIndex] = uint16_t((red << 11) | (green << 5) | blue);
            }
        }
    }

    void effects(const Scene& sceneData, const CarView* cars, const PickupView* pickups, int count,
                 const Texture* art, RankLabel* labels) {
        for (int pickupIndex = 0; pickupIndex < count; pickupIndex = pickupIndex + 1) {
            auto& pickup = pickups[pickupIndex];
            Vector3 pickupPosition;
            Vector3 roadForward;
            Vector3 roadSide;
            roadPose(sceneData, pickup.section, pickup.lateral, pickupPosition, roadForward,
                     roadSide);
            Vector3 centre = pickupPosition + Vector3{0, 105 + sinf(pickup.time * 3) * 8, 0};
            float glow = .9f + .1f * sinf(pickup.time * 4);
            uint16_t colour;
            if (pickup.kind == 1) {
                colour = 0xff20;
            } else if (pickup.kind == 2) {
                colour = 0xffff;
            } else {
                colour = 0x05ff;
            }
            billboard(art[244], centre, 250, 280, unsigned(220 * glow), true, colour);
            billboard(art[244], centre, 160, 180, 180, true, colour);
            if (pickup.kind) {
                int pickupSpriteIndex;
                if (pickup.kind == 1) {
                    pickupSpriteIndex = 242;
                } else {
                    pickupSpriteIndex = 243;
                }
                billboard(art[pickupSpriteIndex], centre, 140, 140);
            } else {
                billboard(art[45], centre, 115 + 8 * sinf(pickup.time * 2), 185);
            }
        }
        for (int carIndex = 1; carIndex < 8; carIndex = carIndex + 1) {
            auto& carView = cars[carIndex];
            labels[carIndex] = {};
            if (!carView.visible) {
                continue;
            }
            Vector3 carPosition;
            Vector3 roadForward;
            Vector3 roadSide;
            roadPose(sceneData, carView.section, carView.lateral, carPosition, roadForward,
                     roadSide);
            if (carView.wreck > 0) {
                float wreckTime = carView.wreck;
                for (int sparkIndex = 0; sparkIndex < 4; sparkIndex = sparkIndex + 1) {
                    float sparkTime = wreckTime + sparkIndex * .07f;
                    Vector3 spark = carPosition +
                                    roadSide * (sinf(sparkIndex * 7.f) * 100 * sparkTime) +
                                    roadForward * (cosf(sparkIndex * 5.f) * 100 * sparkTime) +
                                    Vector3{0, 20 + carView.lift * (.4f + .13f * sparkIndex), 0};
                    billboard(art[49], spark, 16 + 20 * wreckTime, 28 + 36 * wreckTime,
                              unsigned((1 - wreckTime) * 230), true);
                    billboard(art[50],
                              carPosition - roadForward * (sparkIndex * 40.f) +
                                  Vector3{0, 30 + sparkTime * 80, 0},
                              50 + sparkTime * 120, 60 + sparkTime * 130,
                              unsigned((1 - wreckTime) * 130));
                }
            } else {
                float screenX;
                float screenY;
                float cameraDepth;
                if (project(carPosition + Vector3{0, 125, 0}, screenX, screenY, cameraDepth) &&
                    cameraDepth > 180 && cameraDepth < 6500 && screenX >= 0 &&
                    screenX < screenWidth && screenY >= 0 && screenY < screenHeight) {
                    uint16_t labelDepth = uint16_t(low(65535, 524288 * reciprocal(cameraDepth)));
                    if (depthAt(int(screenX), int(screenY)) <= labelDepth + 2) {
                        labels[carIndex] = {
                            int(screenX), int(screenY), carView.rank,
                            int(low(20, high(10, 20000 * reciprocal(cameraDepth))))};
                    }
                }
            }
        }
        const auto& playerView = cars[0];
        CarPose pose(sceneData, playerView);
        if (playerView.boost) {
            float flicker =
                1 + .13f * sinf(playerView.time * 71) + .09f * sinf(playerView.time * 113);
            for (int exhaustSide = -1; exhaustSide <= 1; exhaustSide = exhaustSide + 2) {
                Vector3 exhaust = pose.point({exhaustSide * 18.f, 15, 70});
                billboard(art[45 + playerView.boost], exhaust - pose.front * (18 * flicker),
                          33 * flicker, 65 * flicker, 255, true);
                for (int flameIndex = 0; flameIndex < 3; flameIndex = flameIndex + 1) {
                    billboard(art[46], exhaust - pose.front * (8 + flameIndex * 14 * flicker),
                              14 - flameIndex * 3, 30 - flameIndex * 6, 220 - flameIndex * 40,
                              true);
                }
            }
        }
    }

    void smoke(const SmokeParticle* particles, int count) {
        // Independent world-space, expanding 3D puffs. No image tied to a wheel or
        // camera-facing rectangle. Depth-tested, sorted back-to-front, no z writes.
        int order[24];
        int visibleCount = 0;
        float depths[24];
        for (int particleIndex = 0; particleIndex < count && particleIndex < 24;
             particleIndex = particleIndex + 1) {
            if (particles[particleIndex].life > 0) {
                float cameraDepth = view(particles[particleIndex].position).coordinateZ;
                if (cameraDepth < 10 || cameraDepth > 2500) {
                    continue;
                }
                int insertionIndex = visibleCount;
                visibleCount = visibleCount + 1;
                while (insertionIndex > 0 && depths[insertionIndex - 1] < cameraDepth) {
                    depths[insertionIndex] = depths[insertionIndex - 1];
                    order[insertionIndex] = order[insertionIndex - 1];
                    insertionIndex = insertionIndex - 1;
                }
                depths[insertionIndex] = cameraDepth;
                order[insertionIndex] = particleIndex;
            }
        }
        static const int faces[8][3] = {{0, 2, 4}, {0, 4, 3}, {0, 3, 5}, {0, 5, 2},
                                        {1, 4, 2}, {1, 3, 4}, {1, 5, 3}, {1, 2, 5}};
        for (int sortedIndex = 0; sortedIndex < visibleCount; sortedIndex = sortedIndex + 1) {
            const auto& particle = particles[order[sortedIndex]];
            float ageFraction = particle.age / particle.life;
            float radius = particle.radius + 24 * ageFraction;
            float rotation = particle.phase + particle.age * .8f;
            float rotationSine = sinf(rotation);
            float rotationCosine = cosf(rotation);
            Vector3 vertices[6];
            Vector3 axis[6] = {{0, radius * .8f, 0}, {0, -radius * .55f, 0}, {radius, 0, 0},
                               {-radius, 0, 0},      {0, 0, radius},         {0, 0, -radius}};
            for (int vertexIndex = 0; vertexIndex < 6; vertexIndex = vertexIndex + 1) {
                auto localVertex = axis[vertexIndex];
                vertices[vertexIndex] =
                    view(particle.position + Vector3{localVertex.coordinateX * rotationCosine +
                                                         localVertex.coordinateZ * rotationSine,
                                                     localVertex.coordinateY,
                                                     -localVertex.coordinateX * rotationSine +
                                                         localVertex.coordinateZ * rotationCosine});
            }
            for (int faceIndex = 0; faceIndex < 8; faceIndex = faceIndex + 1) {
                uint16_t color;
                if (faceIndex < 4) {
                    color = 0xce59;
                } else {
                    color = 0x9cd3;
                }
                Texture material{1,       1,    &color,
                                 nullptr, true, uint8_t((1 - ageFraction) * (1 - ageFraction) * 58),
                                 false};
                triangle({vertices[faces[faceIndex][0]], 0, 0},
                         {vertices[faces[faceIndex][1]], 0, 0},
                         {vertices[faces[faceIndex][2]], 0, 0}, material, true);
            }
        }
    }

    void group(const Scene& sceneData, const Group& meshGroup, bool cull) {
        bool clipped = false;
        for (unsigned vertexIndex = meshGroup.firstVertex;
             vertexIndex < meshGroup.firstVertex + meshGroup.vertexCount;
             vertexIndex = vertexIndex + 1) {
            if (transformed[vertexIndex].coordinateZ < 8) {
                clipped = true;
                break;
            }
        }
        if (!clipped) {
            // Shared vertices are projected once, rather than three times per face.
            // Groups own disjoint vertex ranges; no later pass needs these view coords.
            for (unsigned vertexIndex = meshGroup.firstVertex;
                 vertexIndex < meshGroup.firstVertex + meshGroup.vertexCount;
                 vertexIndex = vertexIndex + 1) {
                auto vertex = transformed[vertexIndex];
                float inverseDepth = reciprocal(vertex.coordinateZ);
                transformed[vertexIndex] = {
                    width * .5f + vertex.coordinateX * inverseDepth * focal,
                    projectionCenterY - vertex.coordinateY * inverseDepth * focal, inverseDepth};
            }
            for (unsigned faceIndex = meshGroup.first;
                 faceIndex < meshGroup.first + meshGroup.count; faceIndex = faceIndex + 1) {
                const Face& face = sceneData.faces[faceIndex];
                Screen screenTriangle[3];
                for (int cornerIndex = 0; cornerIndex < 3; cornerIndex = cornerIndex + 1) {
                    auto vertex = transformed[face.vertexIndices[cornerIndex]];
                    screenTriangle[cornerIndex] = {
                        vertex.coordinateX, vertex.coordinateY, vertex.coordinateZ,
                        face.textureCoordinates[cornerIndex * 2] * vertex.coordinateZ,
                        face.textureCoordinates[cornerIndex * 2 + 1] * vertex.coordinateZ};
                }
                const auto& texture = sceneData.textures[face.textureIndex];
                if (cull) {
                    raster(screenTriangle[0], screenTriangle[1], screenTriangle[2], texture, true);
                } else {
                    raster(screenTriangle[0], screenTriangle[2], screenTriangle[1], texture,
                           !texture.twoSided);
                }
            }
        } else {
            for (unsigned faceIndex = meshGroup.first;
                 faceIndex < meshGroup.first + meshGroup.count; faceIndex = faceIndex + 1) {
                const Face& face = sceneData.faces[faceIndex];
                Clip clippedTriangle[3];
                for (int cornerIndex = 0; cornerIndex < 3; cornerIndex = cornerIndex + 1) {
                    clippedTriangle[cornerIndex] = {transformed[face.vertexIndices[cornerIndex]],
                                                    face.textureCoordinates[cornerIndex * 2],
                                                    face.textureCoordinates[cornerIndex * 2 + 1]};
                }
                const auto& texture = sceneData.textures[face.textureIndex];
                if (cull) {
                    triangle(clippedTriangle[0], clippedTriangle[1], clippedTriangle[2], texture,
                             true);
                } else {
                    triangle(clippedTriangle[0], clippedTriangle[2], clippedTriangle[1], texture,
                             !texture.twoSided);
                }
            }
        }
    }

    void draw(const Scene& sceneData, float section, float lateral = 0) {
        CarView carView;
        carView.section = section;
        carView.lateral = lateral;
        drawRace(sceneData, &carView, 1);
    }

    void scaleBuffers(bool scaleDepth) {
        if (width == screenWidth && height == screenHeight) {
            return;
        }
        // Cache each low-resolution scanline on the worker stack. Avoid hundreds of
        // thousands of repeated PSRAM reads/divisions; expand once, memcpy duplicates.
        uint16_t row[screenWidth];
        uint16_t depthRow[screenWidth];
        uint16_t map[screenWidth];
        for (int column = 0; column < screenWidth; column = column + 1) {
            map[column] = column * width / screenWidth;
        }
        for (int sourceRow = height - 1; sourceRow >= 0; sourceRow = sourceRow - 1) {
            memcpy(row, pixels + sourceRow * width, width * 2);
            if (scaleDepth) {
                memcpy(depthRow, depth + sourceRow * width, width * 2);
            }
            for (int column = screenWidth - 1; column >= 0; column = column - 1) {
                row[column] = row[map[column]];
                if (scaleDepth) {
                    depthRow[column] = depthRow[map[column]];
                }
            }
            int begin = (sourceRow * screenHeight + height - 1) / height;
            int end = ((sourceRow + 1) * screenHeight + height - 1) / height;
            for (int destinationRow = begin; destinationRow < end;
                 destinationRow = destinationRow + 1) {
                memcpy(pixels + destinationRow * screenWidth, row, screenWidth * 2);
                if (scaleDepth) {
                    memcpy(depth + destinationRow * screenWidth, depthRow, screenWidth * 2);
                }
            }
        }
    }

    void upscale() {
        scaleBuffers(false);
    }
};
} // namespace asphalt4
