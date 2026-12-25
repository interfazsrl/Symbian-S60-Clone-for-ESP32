#pragma once
#define MINIMP3_NO_SIMD
#define MINIMP3_ONLY_MP3
#define MINIMP3_IMPLEMENTATION
#include "vendor/minimp3.h"
#include <atomic>

namespace ultraMp3 {
struct Player {
    const FazHost* host = nullptr;
    void* worker = nullptr;
    void* audioFile = nullptr;
    uint8_t* ringBuffer = nullptr;
    static constexpr unsigned RingCapacityBytes = 131072;
    static constexpr unsigned VisualizationQueueSize = 16;

    // The UI fills the byte ring. The decoder drains it and publishes visualizations to the UI.
    std::atomic<unsigned> bytesConsumed{0};
    std::atomic<unsigned> bytesProduced{0};
    std::atomic<unsigned> queueHead{0};
    std::atomic<unsigned> queueTail{0};
    std::atomic<bool> endOfFile{false};
    std::atomic<bool> decodingFinished{false};
    std::atomic<unsigned> decodedFrames{0};
    std::atomic<unsigned> lastDecodeUs{0};

    mp3dec_t decoder{};
    Analyzer analyzer;
    uint8_t inputBytes[8192];
    int16_t pcmSamples[2304];
    Visual visualizations[VisualizationQueueSize];
    Visual visibleFrame;

    uint32_t seekBaseMs = 0;
    uint32_t fileOffset = 0;
    uint32_t playbackStartMs = 0;
    uint32_t positionMs = 0;
    uint32_t durationMs = 0;
    float decodedTimeMs = 0;
    bool playing = false;
    bool clockAnchored = false;
    bool loadFailed = false;
    uint32_t underruns = 0;
    uint32_t lastRefillUs = 0;
    int lastSampleRateHz = 44100;
    int lastBitrateKbps = 0;

    static void decodeWorker(void* context) {
        auto& playback = *(Player*)context;
        for (;;) {
            playback.host->worker_wait();
            for (int frameIndex = 0; frameIndex < 16; frameIndex = frameIndex + 1) {
                unsigned writeSlot = playback.queueTail.load(std::memory_order_relaxed);
                unsigned readSlot = playback.queueHead.load(std::memory_order_acquire);
                if (writeSlot - readSlot >= VisualizationQueueSize) {
                    break;
                }
                unsigned readOffset = playback.bytesConsumed.load(std::memory_order_relaxed);
                unsigned writeOffset = playback.bytesProduced.load(std::memory_order_acquire);
                unsigned availableBytes = writeOffset - readOffset;
                bool inputEnded = playback.endOfFile.load();
                if (availableBytes < 4096 && !inputEnded) {
                    break;
                }
                if (!availableBytes) {
                    playback.decodingFinished = true;
                    break;
                }
                if (availableBytes > sizeof(playback.inputBytes)) {
                    availableBytes = sizeof(playback.inputBytes);
                }
                for (unsigned byteIndex = 0; byteIndex < availableBytes;
                     byteIndex = byteIndex + 1) {
                    playback.inputBytes[byteIndex] =
                        playback.ringBuffer[(readOffset + byteIndex) % RingCapacityBytes];
                }
                mp3dec_frame_info_t frameInfo{};
                uint32_t decodeStartUs = playback.host->clock_us();
                int sampleCount =
                    mp3dec_decode_frame(&playback.decoder, playback.inputBytes, availableBytes,
                                        playback.pcmSamples, &frameInfo);
                if (frameInfo.frame_bytes <= 0) {
                    if (inputEnded) {
                        playback.bytesConsumed = writeOffset;
                        playback.decodingFinished = true;
                    }
                    break;
                }
                playback.bytesConsumed.store(readOffset + frameInfo.frame_bytes,
                                             std::memory_order_release);
                if (sampleCount > 0 && frameInfo.hz > 0) {
                    Visual& visualization =
                        playback.visualizations[writeSlot % VisualizationQueueSize];
                    playback.analyzer.analyze(playback.pcmSamples, sampleCount, frameInfo.channels,
                                              visualization, frameInfo.hz);
                    playback.decodedTimeMs =
                        playback.decodedTimeMs + (sampleCount * 1000.f / frameInfo.hz);
                    visualization.endTimeMs =
                        playback.seekBaseMs + (uint32_t)playback.decodedTimeMs;
                    visualization.sampleCount = sampleCount;
                    visualization.sampleRateHz = frameInfo.hz;
                    visualization.bitrateKbps = frameInfo.bitrate_kbps;
                    playback.decodedFrames.fetch_add(1);
                    playback.queueTail.store(writeSlot + 1, std::memory_order_release);
                }
                playback.lastDecodeUs = playback.host->clock_us() - decodeStartUs;
            }
        }
    }

    void stopWorker() {
        if (worker) {
            host->worker_stop(worker);
            worker = nullptr;
        }
        if (audioFile) {
            host->close_file(audioFile);
            audioFile = nullptr;
        }
        playing = false;
    }

    void close() {
        stopWorker();
        if (ringBuffer) {
            host->release(ringBuffer);
            ringBuffer = nullptr;
        }
    }

    bool load(const Track& track, uint32_t startTimeMs, bool startPlaying) {
        stopWorker();
        if (!ringBuffer) {
            ringBuffer = (uint8_t*)host->allocate(RingCapacityBytes, 1);
        }
        if (!ringBuffer) {
            return false;
        }
        uint32_t byteOffset = track.firstFrameOffset;
        if (startTimeMs >= track.durationMs) {
            startTimeMs = 0;
        }
        seekBaseMs = 0;
        if (startTimeMs) {
            char seekPath[80];
            snprintf(seekPath, sizeof(seekPath), "%s", track.path);
            char* extension = strrchr(seekPath, '.');
            if (extension) {
                memcpy(extension, ".seek", 6);
            }
            void* seekFile = host->open(host->context, 0, seekPath, 0);
            if (seekFile) {
                uint32_t entryCount = 0;
                host->read(seekFile, &entryCount, 4);
                if (entryCount < 100000) {
                    for (unsigned entryIndex = 0; entryIndex < entryCount;
                         entryIndex = entryIndex + 1) {
                        uint32_t seekEntry[2];
                        if (host->read(seekFile, seekEntry, 8) != 8 || seekEntry[0] > startTimeMs) {
                            break;
                        }
                        seekBaseMs = seekEntry[0];
                        byteOffset = seekEntry[1];
                    }
                }
                host->close_file(seekFile);
            }
        }
        audioFile = host->open(host->context, 0, track.path, 0);
        if (!audioFile || !host->seek(audioFile, byteOffset)) {
            loadFailed = true;
            return false;
        }
        durationMs = track.durationMs;
        queueTail = 0;
        queueHead = 0;
        bytesProduced = 0;
        bytesConsumed = 0;
        decodingFinished = false;
        endOfFile = false;
        lastDecodeUs = 0;
        decodedFrames = 0;
        fileOffset = byteOffset;
        decodedTimeMs = 0;
        visibleFrame = {};
        mp3dec_init(&decoder);
        analyzer.initializeWindow();
        playing = startPlaying;
        clockAnchored = false;
        positionMs = seekBaseMs;
        loadFailed = false;
        underruns = 0;
        if (!host->worker_start(decodeWorker, this, 16384, &worker)) {
            stopWorker();
            loadFailed = true;
            return false;
        }
        refill();
        host->worker_wake(worker);
        return true;
    }

    void refill() {
        if (!audioFile || endOfFile.load()) {
            return;
        }
        unsigned writeOffset = bytesProduced.load();
        unsigned readOffset = bytesConsumed.load(std::memory_order_acquire);
        unsigned freeBytes = RingCapacityBytes - (writeOffset - readOffset);
        if (freeBytes < 8192) {
            return;
        }
        unsigned refillBytes = RingCapacityBytes - writeOffset % RingCapacityBytes;
        if (refillBytes > 16384) {
            refillBytes = 16384;
        }
        if (refillBytes > freeBytes) {
            refillBytes = freeBytes;
        }
        uint32_t refillStartUs = host->clock_us();
        unsigned bytesRead =
            host->read(audioFile, ringBuffer + writeOffset % RingCapacityBytes, refillBytes);
        lastRefillUs = host->clock_us() - refillStartUs;
        fileOffset = fileOffset + bytesRead;
        bytesProduced.store(writeOffset + bytesRead, std::memory_order_release);
        if (bytesRead < refillBytes || fileOffset >= host->file_size(audioFile)) {
            endOfFile = true;
        }
    }

    void toggle(uint32_t nowMs) {
        if (!audioFile) {
            return;
        }
        if (playing) {
            if (clockAnchored) {
                positionMs = nowMs - playbackStartMs;
            }
            playing = false;
        } else {
            playing = true;
            playbackStartMs = nowMs - positionMs;
            clockAnchored = true;
        }
    }

    bool tick(uint32_t nowMs) {
        if (!worker) {
            return false;
        }
        refill();
        unsigned writeSlot = queueTail.load(std::memory_order_acquire);
        unsigned readSlot = queueHead.load();
        bool frameChanged = false;
        // A seek into the last MPEG reservoir can reach EOF without emitting PCM.
        // Anchor that empty tail too, so its remaining milliseconds finish normally.
        if (playing) {
            if (!clockAnchored && (writeSlot != readSlot || decodingFinished.load())) {
                playbackStartMs = nowMs - positionMs;
                clockAnchored = true;
            }
            if (clockAnchored) {
                positionMs = nowMs - playbackStartMs;
            }
            while (readSlot < writeSlot &&
                   visualizations[readSlot % VisualizationQueueSize].endTimeMs <= positionMs) {
                visibleFrame = visualizations[readSlot % VisualizationQueueSize];
                lastSampleRateHz = visibleFrame.sampleRateHz;
                lastBitrateKbps = visibleFrame.bitrateKbps;
                readSlot = readSlot + 1;
                frameChanged = true;
            }
            queueHead.store(readSlot, std::memory_order_release);
            if (writeSlot == readSlot && !decodingFinished && clockAnchored &&
                positionMs > visibleFrame.endTimeMs + 100) {
                underruns = underruns + 1;
                if (visibleFrame.endTimeMs > seekBaseMs) {
                    positionMs = visibleFrame.endTimeMs;
                } else {
                    positionMs = seekBaseMs;
                }
                playbackStartMs = nowMs - positionMs;
            }
        }
        if (writeSlot - readSlot < VisualizationQueueSize) {
            host->worker_wake(worker);
        }
        return frameChanged;
    }

    bool ended() const {
        return playing && decodingFinished && queueHead.load() == queueTail.load() &&
               clockAnchored && positionMs >= durationMs - 30;
    }
};
} // namespace ultraMp3
