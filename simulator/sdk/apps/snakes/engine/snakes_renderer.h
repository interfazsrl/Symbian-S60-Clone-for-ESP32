#pragma once
#include "snakes_resources.h"
#include <algorithm>

namespace snakes {
// Portable CPU rasterizer. It shares the production framebuffer, never uses
// the display SPI or camera peripherals, and has no Symbian dependencies.
class Rasterizer {
    struct Vertex {
        float coordinateX;
        float coordinateY;
        float coordinateZ;
    };

    struct Screen {
        float coordinateX;
        float coordinateY;
        float inverseDepth;
    };

    uint16_t* pixels = nullptr;
    uint16_t* depth = nullptr;
    int width = 240;
    int height = 320;
    Vec3 eye{};
    Vec3 right{1, 0, 0};
    Vec3 up{0, 1, 0};
    Vec3 forward{0, 0, 1};
    float focal = 220;
    float centerY = 110;

    Vertex transform(Vec3 position) const {
        position = position - eye;
        return {dot(position, right), dot(position, up), dot(position, forward)};
    }

    Screen project(Vertex vertex) const {
        return {width * .5f + focal * vertex.coordinateX / vertex.coordinateZ,
                centerY - focal * vertex.coordinateY / vertex.coordinateZ,
                1.f / vertex.coordinateZ};
    }

    static float edge(Screen edgeStart, Screen edgeEnd, float sampleX, float sampleY) {
        return (sampleX - edgeStart.coordinateX) * (edgeEnd.coordinateY - edgeStart.coordinateY) -
               (sampleY - edgeStart.coordinateY) * (edgeEnd.coordinateX - edgeStart.coordinateX);
    }

    void raster(Screen first, Screen second, Screen third, uint16_t color) {
        float area = edge(first, second, third.coordinateX, third.coordinateY);
        if (fabsf(area) < .001f) {
            return;
        }
        if (area < 0) {
            std::swap(second, third);
            area = -area;
        }
        int firstRow = std::max(
            0,
            int(ceilf(std::min(first.coordinateY, std::min(second.coordinateY, third.coordinateY)) -
                      .5f)));
        int lastRow = std::min(
            height - 1,
            int(ceilf(std::max(first.coordinateY, std::max(second.coordinateY, third.coordinateY)) -
                      .5f)) -
                1);
        if (lastRow < firstRow) {
            return;
        }
        float inverseArea = 1.f / area;
        // One inverse-depth plane per triangle; visit only covered scanline spans.
        // The old bounding-box loop evaluated three edges and three products at
        // every pixel, including pixels outside the triangle.
        const float depthGradientX =
            ((third.coordinateY - second.coordinateY) * first.inverseDepth +
             (first.coordinateY - third.coordinateY) * second.inverseDepth +
             (second.coordinateY - first.coordinateY) * third.inverseDepth) *
            inverseArea;
        const float depthGradientY =
            ((second.coordinateX - third.coordinateX) * first.inverseDepth +
             (third.coordinateX - first.coordinateX) * second.inverseDepth +
             (first.coordinateX - second.coordinateX) * third.inverseDepth) *
            inverseArea;
        const float depthOrigin = first.inverseDepth - depthGradientX * first.coordinateX -
                                  depthGradientY * first.coordinateY;
        Screen vertices[3] = {first, second, third};
        float slopes[3];
        for (int edgeIndex = 0; edgeIndex < 3; edgeIndex = edgeIndex + 1) {
            auto edgeStart = vertices[edgeIndex];
            auto edgeEnd = vertices[(edgeIndex + 1) % 3];
            if (fabsf(edgeEnd.coordinateY - edgeStart.coordinateY) > 1e-8f) {
                slopes[edgeIndex] = (edgeEnd.coordinateX - edgeStart.coordinateX) /
                                    (edgeEnd.coordinateY - edgeStart.coordinateY);
            } else {
                slopes[edgeIndex] = 0;
            }
        }
        for (int row = firstRow; row <= lastRow; row = row + 1) {
            float sampleY = row + .5f;
            float left = 1e9f;
            float right = -1e9f;
            for (int edgeIndex = 0; edgeIndex < 3; edgeIndex = edgeIndex + 1) {
                Screen edgeStart = vertices[edgeIndex];
                Screen edgeEnd = vertices[(edgeIndex + 1) % 3];
                if (edgeStart.coordinateY > edgeEnd.coordinateY) {
                    std::swap(edgeStart, edgeEnd);
                }
                if (sampleY < edgeStart.coordinateY || sampleY >= edgeEnd.coordinateY ||
                    edgeEnd.coordinateY - edgeStart.coordinateY < 1e-8f) {
                    continue;
                }
                float intersectionX =
                    edgeStart.coordinateX + (sampleY - edgeStart.coordinateY) * slopes[edgeIndex];
                left = std::min(left, intersectionX);
                right = std::max(right, intersectionX);
            }
            if (left >= right) {
                continue;
            }
            int firstColumn = std::max(0, int(ceilf(left - .5f)));
            int lastColumn = std::min(width - 1, int(ceilf(right - .5f)) - 1);
            if (lastColumn < firstColumn) {
                continue;
            }
            float inverseDepth =
                depthOrigin + depthGradientX * (firstColumn + .5f) + depthGradientY * sampleY;
            int32_t fixedDepth = int32_t(inverseDepth * 2097152.f);
            int32_t depthStep = int32_t(depthGradientX * 2097152.f);
            int pixelIndex = row * width + firstColumn;
            for (int column = firstColumn; column <= lastColumn; column = column + 1) {
                int depthValue = std::max(0, std::min(65535, int(fixedDepth >> 8)));
                if (depthValue > depth[pixelIndex]) {
                    depth[pixelIndex] = uint16_t(depthValue);
                    pixels[pixelIndex] = color;
                }
                pixelIndex = pixelIndex + 1;
                fixedDepth = fixedDepth + depthStep;
            }
        }
        triangles = triangles + 1;
    }

  public:
    uint32_t triangles = 0;

    void begin(uint16_t* frameBuffer, uint16_t* depthBuffer, int screenWidth = 240,
               int screenHeight = 320, bool clear = true, bool clearDepth = true) {
        pixels = frameBuffer;
        depth = depthBuffer;
        width = screenWidth;
        height = screenHeight;
        triangles = 0;
        if (clear) {
            memset(frameBuffer, 0, screenWidth * screenHeight * 2);
        }
        if (clearDepth) {
            memset(depthBuffer, 0, screenWidth * screenHeight * 2);
        }
        focal = 220;
        centerY = 110;
    }

    void projection(float focalLength, float verticalCenter) {
        focal = focalLength;
        centerY = verticalCenter;
    }

    void camera(Vec3 position, Vec3 target) {
        eye = position;
        forward = unit(target - eye);
        right = unit(cross(forward, {0, 1, 0}));
        up = cross(right, forward);
    }

    static uint16_t rgb(int red, int green, int blue) {
        return uint16_t(((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3));
    }

    static uint16_t shade(uint16_t color, float amount) {
        amount = std::max(0.f, std::min(1.f, amount));
        return uint16_t((int((color >> 11) * amount) << 11) |
                        (int(((color >> 5) & 63) * amount) << 5) | int((color & 31) * amount));
    }

    void triangle(Vec3 first, Vec3 second, Vec3 third, uint16_t color) {
        Vertex inputVertices[4] = {transform(first), transform(second), transform(third)};
        Vertex clippedVertices[4];
        int clippedCount = 0;
        constexpr float nearPlane = .15f;
        for (int vertexIndex = 0; vertexIndex < 3; vertexIndex = vertexIndex + 1) {
            Vertex currentVertex = inputVertices[vertexIndex];
            Vertex nextVertex = inputVertices[(vertexIndex + 1) % 3];
            bool currentInside = currentVertex.coordinateZ >= nearPlane;
            bool nextInside = nextVertex.coordinateZ >= nearPlane;
            if (currentInside) {
                clippedVertices[clippedCount] = currentVertex;
                clippedCount = clippedCount + 1;
            }
            if (currentInside != nextInside) {
                float intersectionFraction = (nearPlane - currentVertex.coordinateZ) /
                                             (nextVertex.coordinateZ - currentVertex.coordinateZ);
                clippedVertices[clippedCount] = {
                    currentVertex.coordinateX +
                        intersectionFraction * (nextVertex.coordinateX - currentVertex.coordinateX),
                    currentVertex.coordinateY +
                        intersectionFraction * (nextVertex.coordinateY - currentVertex.coordinateY),
                    nearPlane};
                clippedCount = clippedCount + 1;
            }
        }
        if (clippedCount < 3) {
            return;
        }
        Screen firstScreenPoint = project(clippedVertices[0]);
        for (int vertexIndex = 1; vertexIndex + 1 < clippedCount; vertexIndex = vertexIndex + 1) {
            raster(firstScreenPoint, project(clippedVertices[vertexIndex]),
                   project(clippedVertices[vertexIndex + 1]), color);
        }
    }

    void quad(Vec3 first, Vec3 second, Vec3 third, Vec3 fourth, uint16_t color) {
        triangle(first, second, third, color);
        triangle(first, third, fourth, color);
    }

    void line(Vec3 lineStart, Vec3 lineEnd, uint16_t color) {
        Vertex startVertex = transform(lineStart);
        Vertex endVertex = transform(lineEnd);
        constexpr float nearPlane = .15f;
        if (startVertex.coordinateZ < nearPlane && endVertex.coordinateZ < nearPlane) {
            return;
        }
        if (startVertex.coordinateZ < nearPlane) {
            float intersectionFraction = (nearPlane - startVertex.coordinateZ) /
                                         (endVertex.coordinateZ - startVertex.coordinateZ);
            startVertex = {
                startVertex.coordinateX +
                    intersectionFraction * (endVertex.coordinateX - startVertex.coordinateX),
                startVertex.coordinateY +
                    intersectionFraction * (endVertex.coordinateY - startVertex.coordinateY),
                nearPlane};
        }
        if (endVertex.coordinateZ < nearPlane) {
            float intersectionFraction = (nearPlane - endVertex.coordinateZ) /
                                         (startVertex.coordinateZ - endVertex.coordinateZ);
            endVertex = {endVertex.coordinateX + intersectionFraction * (startVertex.coordinateX -
                                                                         endVertex.coordinateX),
                         endVertex.coordinateY + intersectionFraction * (startVertex.coordinateY -
                                                                         endVertex.coordinateY),
                         nearPlane};
        }
        Screen startPoint = project(startVertex);
        Screen endPoint = project(endVertex);
        float deltaX = endPoint.coordinateX - startPoint.coordinateX;
        float deltaY = endPoint.coordinateY - startPoint.coordinateY;
        float startFraction = 0;
        float endFraction = 1;
        auto clip = [&](float direction, float distance) {
            if (fabsf(direction) < 1e-8f) {
                return distance >= 0;
            }
            float intersectionFraction = distance / direction;
            if (direction < 0) {
                startFraction = std::max(startFraction, intersectionFraction);
            } else {
                endFraction = std::min(endFraction, intersectionFraction);
            }
            return startFraction <= endFraction;
        };
        if (!clip(-deltaX, startPoint.coordinateX) ||
            !clip(deltaX, width - 1 - startPoint.coordinateX) ||
            !clip(-deltaY, startPoint.coordinateY) ||
            !clip(deltaY, height - 1 - startPoint.coordinateY)) {
            return;
        }
        int steps = std::max(
            1, int(ceilf(std::max(fabsf(deltaX), fabsf(deltaY)) * (endFraction - startFraction))));
        float increment = (endFraction - startFraction) / steps;
        float sampleX = startPoint.coordinateX + deltaX * startFraction + .5f;
        float sampleY = startPoint.coordinateY + deltaY * startFraction + .5f;
        float inverseDepth = startPoint.inverseDepth +
                             (endPoint.inverseDepth - startPoint.inverseDepth) * startFraction;
        const float stepX = deltaX * increment;
        const float stepY = deltaY * increment;
        const float depthStep = (endPoint.inverseDepth - startPoint.inverseDepth) * increment;
        for (int stepIndex = 0; stepIndex <= steps; stepIndex = stepIndex + 1) {
            int pixelX = int(sampleX);
            int pixelY = int(sampleY);
            if (pixelX >= 0 && pixelY >= 0 && pixelX < width && pixelY < height) {
                int pixelIndex = pixelY * width + pixelX;
                int depthValue = std::max(0, std::min(65535, int(inverseDepth * 8192.f)));
                if (depthValue + 49 >= depth[pixelIndex]) {
                    depth[pixelIndex] = std::max(depth[pixelIndex], uint16_t(depthValue));
                    pixels[pixelIndex] = color;
                }
            }
            sampleX = sampleX + stepX;
            sampleY = sampleY + stepY;
            inverseDepth = inverseDepth + depthStep;
        }
    }

    // Horizontal world plane sampled at pixel centres. Perspective and depth
    // are identical to triangle projection, but neighbouring floor cells share
    // a single ray/plane intersection per scanline. Models still use triangles.
    void floorPlane(const uint32_t* colors, int originX, int originZ, int radius, bool hexagonal) {
        const float rowHeight = gridRowHeight(hexagonal);
        int side = radius * 2 + 1;
        const float farPlane =
            dot(Vec3{float(originX), 0, originZ * rowHeight} - eye, forward) +
            (radius + 1) * (fabsf(forward.coordinateX) + fabsf(forward.coordinateZ) * rowHeight);
        constexpr int32_t scale = 1048576;
        constexpr int32_t half = scale / 2;
        constexpr int32_t tileEdge = int(.43f * scale);
        // Compose one scanline in internal task-stack RAM, then write each PSRAM
        // buffer once. Clearing and interleaving per-pixel stores in both external
        // buffers previously cost ~27 ms before any objects were rendered.
        uint16_t rowPixels[240];
        uint16_t rowDepth[240];
        for (int pixelY = 0; pixelY < height; pixelY = pixelY + 1) {
            memset(rowPixels, 0, width * 2);
            memset(rowDepth, 0, width * 2);
            auto flush = [&] {
                memcpy(pixels + pixelY * width, rowPixels, width * 2);
                memcpy(depth + pixelY * width, rowDepth, width * 2);
            };
            float projectionY = (centerY - pixelY - .5f) / focal;
            float rayY = forward.coordinateY + up.coordinateY * projectionY;
            if (rayY >= -.00001f || eye.coordinateY <= 0) {
                flush();
                continue;
            }
            float rayDistance = -eye.coordinateY / rayY;
            if (rayDistance < .15f || rayDistance > farPlane) {
                flush();
                continue;
            }
            uint16_t depthValue = uint16_t(std::min(65535.f, 8192.f / rayDistance));
            float projectionX = (.5f - width * .5f) / focal;
            float worldX = eye.coordinateX +
                           rayDistance * (forward.coordinateX + right.coordinateX * projectionX +
                                          up.coordinateX * projectionY);
            float worldZ = eye.coordinateZ +
                           rayDistance * (forward.coordinateZ + right.coordinateZ * projectionX +
                                          up.coordinateZ * projectionY);
            int32_t fixedX = lroundf(worldX * scale);
            int32_t fixedZ = lroundf(worldZ / rowHeight * scale);
            int32_t stepX = lroundf(rayDistance * right.coordinateX / focal * scale);
            int32_t stepZ = lroundf(rayDistance * right.coordinateZ / focal / rowHeight * scale);

            if (!hexagonal) {
                for (int pixelX = 0; pixelX < width; pixelX = pixelX + 1) {
                    const auto currentX = fixedX;
                    const auto currentZ = fixedZ;
                    fixedX = fixedX + stepX;
                    fixedZ = fixedZ + stepZ;
                    int column = (currentX + half) >> 20;
                    int row = (currentZ + half) >> 20;
                    if (abs(currentX - column * scale) > tileEdge ||
                        abs(currentZ - row * scale) > tileEdge) {
                        continue;
                    }
                    int tileX = column - originX + radius;
                    int tileZ = row - originZ + radius;
                    if (unsigned(tileX) >= unsigned(side) || unsigned(tileZ) >= unsigned(side)) {
                        continue;
                    }
                    uint32_t tileColor = colors[tileZ * side + tileX];
                    if (tileColor) {
                        rowPixels[pixelX] = uint16_t(tileColor);
                        rowDepth[pixelX] = depthValue;
                    }
                }
            } else {
                for (int pixelX = 0; pixelX < width; pixelX = pixelX + 1) {
                    int centerRow = (fixedZ + half) >> 20;
                    for (int rowOffsetIndex = -1; rowOffsetIndex <= 1;
                         rowOffsetIndex = rowOffsetIndex + 1) {
                        int row = centerRow + rowOffsetIndex;
                        int offset = 0;
                        if (row & 1) {
                            offset = half;
                        }
                        int column = (fixedX - offset + half) >> 20;
                        int distanceX = abs(fixedX - column * scale - offset);
                        int distanceZ = abs(fixedZ - row * scale);
                        if (distanceX > int(.415692194f * scale) ||
                            int64_t(distanceZ) * 908093 + int64_t(distanceX) * 605396 >
                                int64_t(503316) * scale) {
                            continue;
                        }
                        int tileX = column - originX + radius;
                        int tileZ = row - originZ + radius;
                        if (unsigned(tileX) >= unsigned(side) ||
                            unsigned(tileZ) >= unsigned(side)) {
                            continue;
                        }
                        uint32_t tileColor = colors[tileZ * side + tileX];
                        if (!tileColor) {
                            continue;
                        }
                        rowPixels[pixelX] = uint16_t(tileColor);
                        rowDepth[pixelX] = depthValue;
                        break;
                    }
                    fixedX = fixedX + stepX;
                    fixedZ = fixedZ + stepZ;
                }
            }
            flush();
        }
    }

    void tile(Vec3 center, bool hexagonal, uint16_t color) {
        if (!hexagonal) {
            constexpr float halfWidth = .43f;
            quad(center + Vec3{-halfWidth, 0, -halfWidth}, center + Vec3{halfWidth, 0, -halfWidth},
                 center + Vec3{halfWidth, 0, halfWidth}, center + Vec3{-halfWidth, 0, halfWidth},
                 color);
            return;
        }
        constexpr float radius = .48f;
        for (int sideIndex = 0; sideIndex < 6; sideIndex = sideIndex + 1) {
            float startAngle = (sideIndex * 60 + 30) * .01745329252f;
            float endAngle = startAngle + 1.047197551f;
            triangle(center, center + Vec3{cosf(startAngle) * radius, 0, sinf(startAngle) * radius},
                     center + Vec3{cosf(endAngle) * radius, 0, sinf(endAngle) * radius}, color);
        }
    }

    void box(Vec3 center, float halfWidth, float boxHeight, uint16_t color) {
        Vec3 corners[8] = {
            {center.coordinateX - halfWidth, center.coordinateY, center.coordinateZ - halfWidth},
            {center.coordinateX + halfWidth, center.coordinateY, center.coordinateZ - halfWidth},
            {center.coordinateX + halfWidth, center.coordinateY, center.coordinateZ + halfWidth},
            {center.coordinateX - halfWidth, center.coordinateY, center.coordinateZ + halfWidth},
            {center.coordinateX - halfWidth, center.coordinateY + boxHeight,
             center.coordinateZ - halfWidth},
            {center.coordinateX + halfWidth, center.coordinateY + boxHeight,
             center.coordinateZ - halfWidth},
            {center.coordinateX + halfWidth, center.coordinateY + boxHeight,
             center.coordinateZ + halfWidth},
            {center.coordinateX - halfWidth, center.coordinateY + boxHeight,
             center.coordinateZ + halfWidth}};
        quad(corners[4], corners[5], corners[6], corners[7], color);
        for (int cornerIndex = 0; cornerIndex < 4; cornerIndex = cornerIndex + 1) {
            int nextCorner = (cornerIndex + 1) % 4;
            quad(corners[cornerIndex], corners[nextCorner], corners[nextCorner + 4],
                 corners[cornerIndex + 4], shade(color, .6f));
            line(corners[cornerIndex + 4], corners[nextCorner + 4], 0xffff);
            line(corners[cornerIndex], corners[cornerIndex + 4], 0xffff);
        }
    }

    void model(const Mesh& mesh, Vec3 position, float angle, uint16_t color, int frame = 0,
               float scale = 1) {
        float sine = sinf(angle);
        float cosine = cosf(angle);
        auto point = [&](Vec3 vertex) {
            return position +
                   Vec3{(vertex.coordinateX * cosine + vertex.coordinateZ * sine) * scale,
                        vertex.coordinateY * scale,
                        (-vertex.coordinateX * sine + vertex.coordinateZ * cosine) * scale};
        };
        for (const auto& group : mesh.groups) {
            for (int triangleIndex = 0; triangleIndex < group.triangles;
                 triangleIndex = triangleIndex + 1) {
                auto* indices = group.indices + triangleIndex * 6;
                Vec3 first = point(group.vertex(readLittleEndian16(indices), frame));
                Vec3 second = point(group.vertex(readLittleEndian16(indices + 2), frame));
                Vec3 third = point(group.vertex(readLittleEndian16(indices + 4), frame));
                float light =
                    .45f + .55f * fabsf(unit(cross(second - first, third - first)).coordinateY);
                triangle(first, second, third, shade(color, light));
                line(first, second, 0xffff);
                line(second, third, 0xffff);
                line(third, first, 0xffff);
            }
        }
    }

    // Original player meshes and pentagonal profile, recovered by executing
    // the original constructor (not an inferred cylinder from screenshots).
    void playerModel(const Mesh& mesh, Vec3 position, Vec3 facing, uint16_t color, Bytes edges) {
        Vec3 lateral = unit(cross(facing, {0, 1, 0}));
        for (const auto& group : mesh.groups) {
            std::vector<Vec3> vertices(group.vertices);
            for (int vertexIndex = 0; vertexIndex < group.vertices; vertexIndex = vertexIndex + 1) {
                auto vertex = group.vertex(vertexIndex);
                vertices[vertexIndex] = position + lateral * vertex.coordinateX +
                                        Vec3{0, vertex.coordinateY, 0} +
                                        facing * vertex.coordinateZ;
            }
            for (int triangleIndex = 0; triangleIndex < group.triangles;
                 triangleIndex = triangleIndex + 1) {
                auto indices = group.indices + triangleIndex * 6;
                auto first = vertices[readLittleEndian16(indices)];
                auto second = vertices[readLittleEndian16(indices + 2)];
                auto third = vertices[readLittleEndian16(indices + 4)];
                triangle(first, second, third, color);
            }
            for (size_t edgeOffset = 0; edgeOffset + 3 < edges.byteCount;
                 edgeOffset = edgeOffset + 4) {
                unsigned startIndex = readLittleEndian16(edges.bytes + edgeOffset);
                unsigned endIndex = readLittleEndian16(edges.bytes + edgeOffset + 2);
                if (startIndex < vertices.size() && endIndex < vertices.size()) {
                    line(vertices[startIndex], vertices[endIndex], 0xffff);
                }
            }
        }
    }

    bool visible(Vec3 position, float radius = 1.f) const {
        auto vertex = transform(position);
        return vertex.coordinateZ >= -radius &&
               fabsf(vertex.coordinateX) * focal <=
                   (vertex.coordinateZ + radius) * width * .5f + radius * focal &&
               vertex.coordinateY * focal <=
                   (vertex.coordinateZ + radius) * centerY + radius * focal &&
               -vertex.coordinateY * focal <=
                   (vertex.coordinateZ + radius) * (height - centerY) + radius * focal;
    }

    void playerSection(Vec3 sectionStart, Vec3 sectionEnd, Vec3 startDirection, Vec3 endDirection,
                       const Vec3* profile, uint16_t color, Bytes edges) {
        Vec3 startRight = unit(cross(startDirection, {0, 1, 0}));
        Vec3 endRight = unit(cross(endDirection, {0, 1, 0}));
        Vec3 startVertices[5];
        Vec3 endVertices[5];
        for (int profileIndex = 0; profileIndex < 5; profileIndex = profileIndex + 1) {
            startVertices[profileIndex] = sectionStart +
                                          startRight * profile[profileIndex].coordinateX +
                                          Vec3{0, profile[profileIndex].coordinateY, 0};
            endVertices[profileIndex] = sectionEnd + endRight * profile[profileIndex].coordinateX +
                                        Vec3{0, profile[profileIndex].coordinateY, 0};
        }
        for (int profileIndex = 0; profileIndex < 5; profileIndex = profileIndex + 1) {
            int nextIndex = (profileIndex + 1) % 5;
            quad(startVertices[profileIndex], startVertices[nextIndex], endVertices[nextIndex],
                 endVertices[profileIndex], color);
        }
        auto profileVertex = [&](unsigned index) {
            if (index < 5) {
                return startVertices[index];
            }
            return endVertices[index - 5];
        };
        for (size_t edgeOffset = 0; edgeOffset + 3 < edges.byteCount; edgeOffset = edgeOffset + 4) {
            unsigned startIndex = readLittleEndian16(edges.bytes + edgeOffset);
            unsigned endIndex = readLittleEndian16(edges.bytes + edgeOffset + 2);
            if (startIndex < 10 && endIndex < 10) {
                line(profileVertex(startIndex), profileVertex(endIndex), 0xffff);
            }
        }
    }

    void billboard(const Mesh& mesh, Vec3 center, uint16_t color, int frame, float scale) {
        auto point = [&](Vec3 vertex) {
            return center + right * (vertex.coordinateX * scale) +
                   up * (vertex.coordinateY * scale) + forward * (vertex.coordinateZ * scale);
        };
        for (const auto& group : mesh.groups) {
            for (int triangleIndex = 0; triangleIndex < group.triangles;
                 triangleIndex = triangleIndex + 1) {
                auto* indices = group.indices + triangleIndex * 6;
                triangle(point(group.vertex(readLittleEndian16(indices), frame)),
                         point(group.vertex(readLittleEndian16(indices + 2), frame)),
                         point(group.vertex(readLittleEndian16(indices + 4), frame)), color);
            }
        }
    }

    void sprite(const Sprite& image, int left, int top, int frame = 0, uint8_t opacity = 255) {
        if (!image.data) {
            return;
        }
        for (int sourceY = 0; sourceY < image.height; sourceY = sourceY + 1) {
            for (int sourceX = 0; sourceX < image.width; sourceX = sourceX + 1) {
                int pixelX = left + sourceX;
                int pixelY = top + sourceY;
                if (pixelX < 0 || pixelY < 0 || pixelX >= width || pixelY >= height) {
                    continue;
                }
                uint8_t alpha = unsigned(image.alpha(sourceX, sourceY, frame)) * opacity / 255;
                if (!alpha) {
                    continue;
                }
                auto& destination = pixels[pixelY * width + pixelX];
                uint16_t color = image.color(sourceX, sourceY, frame);
                if (alpha == 255) {
                    destination = color;
                } else {
                    destination = uint16_t(
                        ((((color >> 11) * alpha + (destination >> 11) * (255 - alpha)) / 255)
                         << 11) |
                        (((((color >> 5) & 63) * alpha +
                           ((destination >> 5) & 63) * (255 - alpha)) /
                          255)
                         << 5) |
                        (((color & 31) * alpha + (destination & 31) * (255 - alpha)) / 255));
                }
            }
        }
    }
};
} // namespace snakes
