#pragma once
#include <esp_camera.h>
#include "display_board.h"

// Keep the UI orientation independent of the physical camera mounting.
// Decode the QVGA JPEG at 180x135, then rotate left and mirror across the
// vertical axis. Both sprites use the same 16-bit pixel representation.
class CameraPreview {
  public:
    explicit CameraPreview(TestDisplay& lcd) : lcd_(lcd), decoded_(&lcd), oriented_(&lcd) {
    }

    bool begin() {
        decoded_.setColorDepth(16);
        oriented_.setColorDepth(16);
        decoded_.setPsram(true);
        oriented_.setPsram(true);
        if (!decoded_.createSprite(kWidth, kHeight) || !oriented_.createSprite(kHeight, kWidth)) {
            end();
            return false;
        }
        Serial.println("CAMERA_TRANSFORM CCW90 then MIRROR_VERTICAL_AXIS; preview=135x180");
        return true;
    }

    void end() {
        lcd_.waitDMA();
        decoded_.deleteSprite();
        oriented_.deleteSprite();
    }

    bool render(const camera_fb_t* frame) {
        if (!frame || frame->format != PIXFORMAT_JPEG || !frame->width || !decoded_.getBuffer() ||
            !oriented_.getBuffer()) {
            return false;
        }
        const float scale = static_cast<float>(kWidth) / frame->width;
        if (!decoded_.drawJpg(frame->buf, frame->len, 0, 0, kWidth, kHeight, 0, 0, scale)) {
            return false;
        }
        lcd_.waitDMA();
        const auto* source = static_cast<const uint16_t*>(decoded_.getBuffer());
        auto* destination = static_cast<uint16_t*>(oriented_.getBuffer());
        // CCW90: (x,y) -> (y,W-1-x); mirror left/right: -> (H-1-y,W-1-x).
        // LovyanGFX 16-bit sprite rows have no sub-byte/palette stride padding.
        for (int positionY = 0; positionY < kHeight; positionY = positionY + 1) {
            for (int positionX = 0; positionX < kWidth; positionX = positionX + 1) {
                destination[(kWidth - 1 - positionX) * kHeight + (kHeight - 1 - positionY)] =
                    source[positionY * kWidth + positionX];
            }
        }
        oriented_.pushSprite((board::kWidth - kHeight) / 2, 68);
        lcd_.waitDMA();
        return true;
    }

  private:
    static constexpr int kWidth = 180;
    static constexpr int kHeight = 135;
    TestDisplay& lcd_;
    lgfx::LGFX_Sprite decoded_;
    lgfx::LGFX_Sprite oriented_;
};
