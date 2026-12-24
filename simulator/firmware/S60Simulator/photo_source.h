#pragma once
#include "photo_orientation.h"

// Decode only at the requested output size; carousel thumbnails never need a
// full-screen intermediate bitmap. Both consumers use the original orientation.
struct PhotoSource {
    uint8_t* data = nullptr;
    size_t size = 0;
    int width = 0;
    int height = 0;
    bool png = false;
    bool rotated = false;

    ~PhotoSource() {
        heap_caps_free(data);
    }

    bool load(const String& path) {
        File file = SD_MMC.open(path);
        if (!file || file.size() < 24 || file.size() > 4 * 1024 * 1024) {
            return false;
        }
        size = file.size();
        data = (uint8_t*)heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!data) {
            file.close();
            return false;
        }
        bool ok = file.read(data, size) == size;
        file.close();
        if (!ok) {
            return false;
        }
        png = memcmp(data, "\x89PNG\r\n\x1a\n", 8) == 0;
        if (png) {
            uint32_t imageWidth = (uint32_t(data[16]) << 24) | (uint32_t(data[17]) << 16) |
                                  (uint32_t(data[18]) << 8) | data[19];
            uint32_t imageHeight = (uint32_t(data[20]) << 24) | (uint32_t(data[21]) << 16) |
                                   (uint32_t(data[22]) << 8) | data[23];
            if (imageWidth > 32768 || imageHeight > 32768) {
                return false;
            }
            width = imageWidth;
            height = imageHeight;
        } else if (data[0] == 0xff && data[1] == 0xd8) {
            for (size_t index = 2; index + 9 < size;) {
                if (data[index] != 0xff) {
                    index = index + 1;
                    continue;
                }
                uint8_t tag = data[index + 1];
                if (tag == 0xd9 || tag == 0xda) {
                    break;
                }
                if (tag == 0xd8 || tag == 0x01) {
                    index = index + 2;
                    continue;
                }
                unsigned length = (data[index + 2] << 8) | data[index + 3];
                if (length < 2 || index + length + 2 > size) {
                    break;
                }
                if (tag == 0xc0 || tag == 0xc2) {
                    height = (data[index + 5] << 8) | data[index + 6];
                    width = (data[index + 7] << 8) | data[index + 8];
                    break;
                }
                index = index + (length + 2);
            }
        }
        rotated = size >= 2 + sizeof(photoOrientationExif) &&
                  memcmp(data + 2, photoOrientationExif, sizeof(photoOrientationExif)) == 0;
        return width > 0 && height > 0 && width <= 32768 && height <= 32768;
    }

    bool decode(lgfx::LGFX_Sprite& sprite, int sourceWidth, int sourceHeight, float scale) {
        if (png) {
            return sprite.drawPng(data, size, 0, 0, sourceWidth, sourceHeight, 0, 0, scale);
        } else {
            return sprite.drawJpg(data, size, 0, 0, sourceWidth, sourceHeight, 0, 0, scale);
        }
    }
};
