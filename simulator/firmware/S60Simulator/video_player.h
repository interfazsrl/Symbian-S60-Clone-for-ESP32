#pragma once
#include <Arduino.h>
#include <SD_MMC.h>
#include <esp_heap_caps.h>
#include <LovyanGFX.hpp>
#include "video_avi.h"

// Silent, real MJPEG playback. No audio device is opened. Indexing performs at
// most 32 chunk reads / 4 ms per tick; decoding performs at most one JPEG.
class VideoPlayer {
    struct Reader {
        File& videoFile;

        bool readAt(uint32_t fileOffset, void* destination, size_t size) {
            return videoFile.seek(fileOffset) &&
                   videoFile.read(static_cast<uint8_t*>(destination), size) == size;
        }
    };

    File file_;
    videofile::Info info_;
    videofile::Walker walker_;
    videofile::Frame* index_ = nullptr;
    uint32_t count_ = 0;
    uint32_t capacity_ = 0;
    uint8_t* jpeg_ = nullptr;
    size_t jpegCapacity_ = 0;
    lgfx::LGFX_Sprite decoded_;
    bool valid_ = false;
    bool running_ = false;
    bool ended_ = false;
    bool clockStarted_ = false;
    bool haveFrame_ = false;
    uint32_t position_ = 0;
    uint32_t anchorPosition_ = 0;
    uint32_t anchorNow_ = 0;
    uint32_t rendered_ = UINT32_MAX;
    uint32_t decodedCount_ = 0;
    int width_ = 0;
    int height_ = 0;
    char error_[96] = {};

    bool fail(const char* message) {
        snprintf(error_, sizeof(error_), "%s", message);
        running_ = false;
        valid_ = false;
        return false;
    }

    bool growIndex() {
        if (count_ < capacity_) {
            return true;
        }
        if (count_ >= 120000) {
            return fail("Video exceeds 120000 frames");
        }
        uint32_t next;
        if (capacity_) {
            next = capacity_ * 2;
        } else {
            next = 1024;
        }
        if (next > 120000) {
            next = 120000;
        }
        auto* memory = static_cast<videofile::Frame*>(heap_caps_realloc(
            index_, next * sizeof(videofile::Frame), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!memory) {
            return fail("Not enough video index memory");
        }
        index_ = memory;
        capacity_ = next;
        return true;
    }

    uint32_t currentTime(uint32_t now) const {
        if (running_ && clockStarted_) {
            return anchorPosition_ + uint32_t(now - anchorNow_);
        } else {
            return position_;
        }
    }

    bool decode(uint32_t frame) {
        if (frame >= count_) {
            return false;
        }
        auto entry = index_[frame];
        // AVI permits an empty compressed chunk to repeat the preceding image.
        // For a seek into an empty frame, resolve its preceding real JPEG explicitly.
        uint32_t actual = frame;
        while (!entry.size && actual) {

            actual = actual - 1;
            entry = index_[actual];
        }
        if (!entry.size) {
            return fail("AVI starts with an empty frame");
        }
        if (entry.size > jpegCapacity_) {
            auto* memory = static_cast<uint8_t*>(
                heap_caps_realloc(jpeg_, entry.size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            if (!memory) {
                return fail("Not enough JPEG memory");
            }
            jpeg_ = memory;
            jpegCapacity_ = entry.size;
        }
        Reader reader{file_};
        if (!reader.readAt(entry.offset, jpeg_, entry.size)) {
            return fail("Could not read video frame");
        }
        unsigned imageWidth = 0;
        unsigned imageHeight = 0;
        if (!videofile::jpegSize(jpeg_, entry.size, imageWidth, imageHeight)) {
            return fail("Video needs baseline JPEG frames");
        }
        if (imageWidth != info_.width || imageHeight != info_.height) {
            return fail("AVI frame dimensions changed");
        }
        decoded_.fillScreen(0);
        float scale = float(width_) / float(imageWidth);
        if (float(height_) / float(imageHeight) < scale) {
            scale = float(height_) / float(imageHeight);
        }
        if (!decoded_.drawJpg(jpeg_, entry.size, 0, 0, width_, height_, 0, 0, scale)) {
            return fail("Could not decode video frame");
        }
        // LovyanGFX stores 16-bit sprite pixels in display byte order. The renderer
        // consumes native RGB565, so normalize once per frame, not once per blit.
        auto* data = static_cast<uint16_t*>(decoded_.getBuffer());
        for (int index = 0; index < width_ * height_; index = index + 1) {
            uint16_t color = data[index];
            data[index] = uint16_t((color << 8) | (color >> 8));
        }
        rendered_ = frame;
        decodedCount_ = decodedCount_ + 1;
        haveFrame_ = true;
        return true;
    }

  public:
    VideoPlayer() : decoded_(nullptr) {
    }

    ~VideoPlayer() {
        close();
    }

    VideoPlayer(const VideoPlayer&) = delete;
    VideoPlayer& operator=(const VideoPlayer&) = delete;

    void close() {
        file_.close();
        heap_caps_free(index_);
        index_ = nullptr;
        capacity_ = 0;
        count_ = 0;
        heap_caps_free(jpeg_);
        jpeg_ = nullptr;
        jpegCapacity_ = 0;
        decoded_.deleteSprite();
        info_ = videofile::Info{};
        walker_ = videofile::Walker{};
        haveFrame_ = false;
        clockStarted_ = false;
        ended_ = false;
        running_ = false;
        valid_ = false;
        decodedCount_ = 0;
        anchorNow_ = 0;
        anchorPosition_ = 0;
        position_ = 0;
        rendered_ = UINT32_MAX;
        height_ = 0;
        width_ = 0;
        error_[0] = 0;
    }

    bool open(const String& path, bool autoplay = true) {
        close();
        file_ = SD_MMC.open(path, FILE_READ);
        if (!file_ || file_.isDirectory()) {
            return fail("Could not open video on card");
        }
        if (file_.size() > UINT32_MAX) {
            return fail("AVI file is too large");
        }
        Reader reader{file_};
        const char* message = nullptr;
        if (!videofile::open(reader, uint32_t(file_.size()), info_, message)) {
            if (message) {
                return fail(message);
            } else {
                return fail("Invalid AVI");
            }
        }
        float scale = 1.f;
        if (info_.width > 320) {
            scale = 320.f / info_.width;
        }
        if (info_.height * scale > 240) {
            scale = 240.f / info_.height;
        }
        width_ = int(info_.width * scale + .5f);
        height_ = int(info_.height * scale + .5f);
        if (width_ < 1) {
            width_ = 1;
        }
        if (height_ < 1) {
            height_ = 1;
        }
        decoded_.setPsram(true);
        decoded_.setColorDepth(16);
        if (!decoded_.createSprite(width_, height_)) {
            return fail("Not enough video frame memory");
        }
        decoded_.fillScreen(0);
        walker_.begin(info_);
        valid_ = true;
        running_ = autoplay;
        return true;
    }

    bool tick(uint32_t now) {
        if (!valid_) {
            return false;
        }
        bool changed = false;
        Reader reader{file_};
        uint32_t started = millis();
        for (unsigned budget = 0; budget < 32 && !walker_.done && !walker_.error;
             budget = budget + 1) {
            videofile::Frame frame;
            if (walker_.step(reader, frame)) {
                if (!growIndex()) {
                    return true;
                }
                index_[count_] = frame;
                count_ = count_ + 1;
            }
            if (uint32_t(millis() - started) >= 4) {
                break;
            }
        }
        if (walker_.error) {
            fail(walker_.error);
            return true;
        }
        if (walker_.done && !count_) {
            fail("AVI contains no video frames");
            return true;
        }
        uint32_t nowPosition = currentTime(now);
        uint32_t target = info_.frameAt(nowPosition);
        if (walker_.done) {
            info_.frames = count_;
            if (target >= count_) {
                target = count_ - 1;
                position_ = info_.timeAt(count_);
                if (running_ || !ended_) {
                    changed = true;
                }
                running_ = false;
                ended_ = true;
            }
        }
        if (target < count_ && target != rendered_) {
            if (!decode(target)) {
                return true;
            }
            changed = true;
            if (!clockStarted_) {
                anchorNow_ = now;
                anchorPosition_ = nowPosition;
                clockStarted_ = true;
            }
        }
        // An outstanding seek may be ahead of the incremental index. Freeze its
        // clock until its requested frame is available rather than chasing forever.
        if (target >= count_ && !walker_.done) {
            position_ = nowPosition;
            anchorPosition_ = nowPosition;
            anchorNow_ = now;
            clockStarted_ = false;
        } else if (!ended_) {
            position_ = nowPosition;
        }
        return changed;
    }

    void play() {
        if (!valid_) {
            return;
        }
        if (ended_) {
            seek(0);
        }
        if (running_) {
            return;
        }
        running_ = true;
        anchorPosition_ = position_;
        anchorNow_ = millis();
    }

    void pause() {
        if (!valid_) {
            return;
        }
        position_ = currentTime(millis());
        anchorPosition_ = position_;
        running_ = false;
    }

    void toggle() {
        if (running_) {
            pause();
        } else {
            play();
        }
    }

    void stop() {
        if (!valid_) {
            return;
        }
        running_ = false;
        ended_ = false;
        anchorPosition_ = 0;
        position_ = 0;
        anchorNow_ = millis();
        rendered_ = UINT32_MAX;
        clockStarted_ = false;
    }

    void seek(uint32_t milliseconds) {
        if (!valid_) {
            return;
        }
        uint32_t length = durationMs();
        if (length && milliseconds >= length) {
            if (length) {
                milliseconds = length - 1;
            } else {
                milliseconds = 0;
            }
        }
        anchorPosition_ = milliseconds;
        position_ = anchorPosition_;
        anchorNow_ = millis();
        rendered_ = UINT32_MAX;
        clockStarted_ = false;
        ended_ = false;
    }

    bool ready() const {
        return valid_;
    }

    bool playing() const {
        return running_;
    }

    bool eof() const {
        return ended_;
    }

    bool ended() const {
        return ended_;
    }

    bool hasFrame() const {
        return haveFrame_;
    }

    bool indexing() const {
        return valid_ && !walker_.done;
    }

    const char* error() const {
        return error_;
    }

    uint32_t positionMs() const {
        return position_;
    }

    uint32_t durationMs() const {
        if (walker_.done) {
            return info_.timeAt(count_);
        } else {
            return info_.timeAt(info_.frames);
        }
    }

    unsigned sourceWidth() const {
        return info_.width;
    }

    unsigned sourceHeight() const {
        return info_.height;
    }

    uint32_t indexedFrames() const {
        return count_;
    }

    float fps() const {
        if (info_.scale) {
            return float(info_.rate) / info_.scale;
        } else {
            return 0.f;
        }
    }

    uint32_t currentFrame() const {
        return rendered_;
    }

    uint32_t decodedFrames() const {
        return decodedCount_;
    }

    int width() const {
        return width_;
    }

    int height() const {
        return height_;
    }

    const uint16_t* frame() const {
        if (haveFrame_) {
            return static_cast<const uint16_t*>(decoded_.getBuffer());
        } else {
            return nullptr;
        }
    }

    const uint16_t* pixels() const {
        return frame();
    }
};
