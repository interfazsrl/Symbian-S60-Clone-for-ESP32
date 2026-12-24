#pragma once
#include <stdint.h>

// Transport-independent playback clock. This build deliberately emits no audio.
class MusicPlayback {
  public:
    enum Mode {
        Stopped,
        Playing,
        Paused
    };

    Mode mode = Stopped;
    uint32_t duration = 0;
    uint32_t position = 0;
    uint32_t last = 0;
    int index = -1;
    int repeat = 0;
    bool shuffle = false;

    void start(int song, uint32_t length, uint32_t now) {
        index = song;
        duration = length;
        position = 0;
        last = now;
        mode = Playing;
    }

    bool advance(uint32_t now) {
        uint32_t delta = now - last;
        last = now;
        if (mode != Playing) {
            return false;
        }
        uint64_t next = uint64_t(position) + delta;
        if (duration) {
            if (next > duration) {
                position = uint32_t(duration);
            } else {
                position = uint32_t(next);
            }
        } else if (next > 0xffffffffu) {
            position = uint32_t(0xffffffffu);
        } else {
            position = uint32_t(next);
        }
        if (duration && position >= duration) {
            mode = Stopped;
            return true;
        }
        return false;
    }

    void toggle(uint32_t now) {
        advance(now);
        if (index < 0) {
            return;
        }
        if (mode == Playing) {
            mode = Paused;
        } else {
            if (duration && position >= duration) {
                position = 0;
            }
            last = now;
            mode = Playing;
        }
    }

    void stop(uint32_t now) {
        mode = Stopped;
        position = 0;
        last = now;
    }

    void seek(int32_t delta, uint32_t now) {
        advance(now);
        int64_t next = int64_t(position) + delta;
        if (next < 0) {
            next = 0;
        }
        if (duration && next > duration) {
            next = duration;
        }
        position = uint32_t(next);
        last = now;
    }
};
