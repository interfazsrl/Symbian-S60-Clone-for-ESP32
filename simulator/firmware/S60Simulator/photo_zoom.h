#pragma once
#include "photo_source.h"

// The enlarged cache is decoded from the original file, not its thumbnail.
// Dragging copies cache pixels only; it never reopens the file.
class PhotoZoom {
    lgfx::LGFX_Sprite* cache = nullptr;
    String path;
    int decoded = 0;
    int sourceWidth = 0;
    int sourceHeight = 0;
    bool rotated = false;
    int anchorX = 0;
    int anchorY = 0;

  public:
    int percent = 100;
    int panX = 0;
    int panY = 0;
    int width = 0;
    int height = 0;
    int viewportY = 0;
    int viewportH = 320;

    void release() {
        delete cache;
        cache = nullptr;
        decoded = 0;
    }

    void fullscreen(bool value) {
        int positionY;
        int areaHeight;
        if (value) {
            positionY = 0;
            areaHeight = 320;
        } else {
            positionY = 55;
            areaHeight = 220;
        }
        if (positionY != viewportY || areaHeight != viewportH) {
            viewportY = positionY;
            viewportH = areaHeight;
            release();
        }
    }

    void select(const String& value) {
        if (path == value) {
            return;
        }
        release();
        path = value;
        percent = 100;
        panY = 0;
        panX = 0;
    }

    void change(int delta) {
        int next = constrain(percent + delta, 50, 400);
        panX = panX * next / percent;
        panY = panY * next / percent;
        percent = next;
    }

    void reset() {
        percent = 100;
        panY = 0;
        panX = 0;
    }

    void clamp() {
        int maxPanX = max(0, (width - 240) / 2);
        int maxPanY = max(0, (height - viewportH) / 2);
        panX = constrain(panX, -maxPanX, maxPanX);
        panY = constrain(panY, -maxPanY, maxPanY);
    }

    void beginPan() {
        anchorX = panX;
        anchorY = panY;
    }

    void pan(int deltaX, int deltaY) {
        panX = anchorX + deltaX;
        panY = anchorY + deltaY;
        clamp();
    }

    bool draw(Renderer& renderer, const String& value) {
        select(value);
        if (!cache || decoded != percent) {
            release();
            PhotoSource source;
            if (!source.load(path)) {
                return false;
            }
            rotated = source.rotated;
            float fit;
            if (rotated) {
                fit = min(float(viewportH) / source.width, 240.0f / source.height);
            } else {
                fit = min(240.0f / source.width, float(viewportH) / source.height);
            }
            float scale = fit * percent / 100.0f;
            sourceWidth = max(1, int(source.width * scale));
            sourceHeight = max(1, int(source.height * scale));
            if (rotated) {
                width = sourceHeight;
            } else {
                width = sourceWidth;
            }
            if (rotated) {
                height = sourceWidth;
            } else {
                height = sourceHeight;
            }
            cache = new (std::nothrow) lgfx::LGFX_Sprite(&renderer.lcd);
            bool ok = cache != nullptr;
            if (ok) {
                cache->setPsram(true);
                cache->setColorDepth(16);
                ok = cache->createSprite(sourceWidth, sourceHeight) != nullptr;
                if (ok) {
                    cache->fillScreen(0);
                    ok = source.decode(*cache, sourceWidth, sourceHeight, scale);
                }
            }
            if (!ok) {
                release();
                return false;
            }
            decoded = percent;
            clamp();
        }
        int left = (240 - width) / 2 + panX;
        int top = viewportY + (viewportH - height) / 2 + panY;
        for (int positionY = max(viewportY, top);
             positionY < min(viewportY + viewportH, top + height); positionY = positionY + 1) {
            for (int positionX = max(0, left); positionX < min(240, left + width);
                 positionX = positionX + 1) {
                int columnOffset = positionX - left;
                int rowOffset = positionY - top;
                if (rotated) {
                    renderer.pixels[positionY * 240 + positionX] = cache->readPixel(
                        sourceWidth - 1 - rowOffset, sourceHeight - 1 - columnOffset);
                } else {
                    renderer.pixels[positionY * 240 + positionX] =
                        cache->readPixel(columnOffset, rowOffset);
                }
            }
        }
        return true;
    }
};
