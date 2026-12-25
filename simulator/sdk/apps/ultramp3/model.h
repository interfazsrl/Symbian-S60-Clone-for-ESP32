#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>

namespace ultraMp3 {
constexpr int MaximumTrackCount = 64;
constexpr int SpectrumBarCount = 165;
constexpr int WaveformPointCount = 176;
constexpr int TransformSize = 512;

// Recovered from the level-based palette in the owner's S60 1.45 executable.
// The final ramp divides by 52, the preceding ramps by 51. All 256 outputs
// are checked against the isolated original ARM routine (see palette oracle).
inline uint32_t spectrumRgb(unsigned level) {
    if (level > 255) {
        level = 255;
    }
    unsigned red = 0;
    unsigned green = 0;
    unsigned blue = 0;
    if (level < 51) {
        blue = level * 256 / 51;
    } else if (level < 102) {
        blue = 255;
        green = (level - 51) * 256 / 51;
    } else if (level < 153) {
        green = 255;
        blue = 255 - (level - 102) * 256 / 51;
    } else if (level < 204) {
        green = 255;
        red = (level - 153) * 256 / 51;
    } else {
        red = 255;
        green = 255 - (level - 204) * 256 / 52;
    }
    return red << 16 | green << 8 | blue;
}

struct Track {
    char path[64];
    char fileName[96];
    char title[96];
    char artist[64];
    char album[64];
    char year[16];
    char genre[32];
    uint32_t fileBytes;
    uint32_t durationMs;
    uint32_t sampleRateHz;
    uint32_t bitrateKbps;
    uint32_t firstFrameOffset;
};

static_assert(sizeof(Track) == 452, "Disk catalogue layout");

inline uint32_t hashBytes(const void* data, unsigned byteCount) {
    auto* nextByte = (const uint8_t*)data;
    uint32_t hashValue = 2166136261u;
    while (byteCount > 0) {
        byteCount = byteCount - 1;
        hashValue = (hashValue ^ *nextByte) * 16777619u;
        nextByte = nextByte + 1;
    }
    return hashValue;
}

struct Settings {
    // Field order is part of the on-card settings format. The final checksum covers all preceding bytes.
    uint32_t magic = 0x31504d55;
    uint32_t sequenceNumber = 0;
    int skinIndex = 0;
    int visualizerMode = 0;
    int playbackMode = 1;
    int repeatEnabled = 1;
    int showRemainingTime = 1;
    int playWhileMinimized = 1;
    int volume = 7;
    int playlistSize = 0;
    int trackOrder[MaximumTrackCount]{};
    int currentIndex = 0;
    uint32_t positionMs = 0;
    char customLabels[MaximumTrackCount][64]{};
    uint32_t checksum = 0;

    void seal() {
        checksum = hashBytes(this, sizeof(*this) - 4);
    }

    bool valid(int librarySize) const {
        int validIndexLimit;
        if (playlistSize > 0) {
            validIndexLimit = playlistSize;
        } else {
            validIndexLimit = 1;
        }
        if (magic != 0x31504d55 || checksum != hashBytes(this, sizeof(*this) - 4) ||
            skinIndex < 0 || skinIndex > 4 || visualizerMode < 0 || visualizerMode > 2 ||
            playbackMode < 0 || playbackMode > 2 || playlistSize < 0 ||
            playlistSize > MaximumTrackCount || currentIndex < 0 ||
            currentIndex >= validIndexLimit || volume < 0 || volume > 10) {
            return false;
        }
        for (int playlistIndex = 0; playlistIndex < playlistSize;
             playlistIndex = playlistIndex + 1) {
            if (trackOrder[playlistIndex] < 0 || trackOrder[playlistIndex] >= librarySize) {
                return false;
            }
        }
        return true;
    }

    void defaults(int librarySize) {
        playlistSize = librarySize;
        for (int trackIndex = 0; trackIndex < librarySize; trackIndex = trackIndex + 1) {
            trackOrder[trackIndex] = trackIndex;
        }
        seal();
    }

    bool remove(int removedIndex) {
        if (removedIndex < 0 || removedIndex >= playlistSize) {
            return false;
        }
        for (int destinationIndex = removedIndex; destinationIndex + 1 < playlistSize;
             destinationIndex = destinationIndex + 1) {
            trackOrder[destinationIndex] = trackOrder[destinationIndex + 1];
        }
        playlistSize = playlistSize - 1;
        if (currentIndex > removedIndex) {
            currentIndex = currentIndex - 1;
        }
        if (currentIndex >= playlistSize) {
            if (playlistSize) {
                currentIndex = playlistSize - 1;
            } else {
                currentIndex = 0;
            }
        }
        return true;
    }

    int next(int direction, uint32_t randomValue) const {
        if (!playlistSize) {
            return -1;
        }
        if (playbackMode == 0) {
            if (repeatEnabled) {
                return currentIndex;
            } else {
                return -1;
            }
        }
        if (playbackMode == 2 && playlistSize > 1) {
            return (currentIndex + 1 + randomValue % (playlistSize - 1)) % playlistSize;
        }
        int nextIndex = currentIndex + direction;
        if (nextIndex < 0 || nextIndex >= playlistSize) {
            if (repeatEnabled) {
                if (nextIndex < 0) {
                    return playlistSize - 1;
                } else {
                    return 0;
                }
            } else {
                return -1;
            }
        }
        return nextIndex;
    }
};

struct Visual {
    float leftWaveform[WaveformPointCount]{};
    float rightWaveform[WaveformPointCount]{};
    float spectrum[SpectrumBarCount]{};
    uint32_t endTimeMs = 0;
    int sampleCount = 0;
    int sampleRateHz = 0;
    int bitrateKbps = 0;
    float rootMeanSquare = 0;
    float peakAmplitude = 0;
};

// Random playback uses a shuffled round, including manual Next. A timer modulo
// could repeatedly choose the sequential neighbour on a small playlist.
struct ShuffleOrder {
    bool playedIndices[MaximumTrackCount]{};
    uint32_t playlistSignature = 0;
    uint32_t randomState = 0x9e3779b9u;
    int expectedIndex = -1;
    int previousIndex = -1;

    void reset() {
        playlistSignature = 0;
        previousIndex = -1;
        expectedIndex = -1;
        memset(playedIndices, 0, sizeof(playedIndices));
    }

    int choose(const Settings& settings, int direction, bool automatic, uint32_t entropy) {
        if (!settings.playlistSize) {
            return -1;
        }
        uint32_t currentSignature =
            hashBytes(settings.trackOrder, settings.playlistSize * sizeof(int)) ^
            uint32_t(settings.playlistSize);
        if (playlistSignature != currentSignature || expectedIndex != settings.currentIndex) {
            reset();
            playlistSignature = currentSignature;
            expectedIndex = settings.currentIndex;
            playedIndices[settings.currentIndex] = true;
            randomState = randomState ^ entropy;
        }
        if (direction < 0 && !automatic && previousIndex >= 0) {
            int previousSelection = previousIndex;
            previousIndex = settings.currentIndex;
            expectedIndex = previousSelection;
            return previousSelection;
        }
        int availableIndices[MaximumTrackCount];
        int availableCount = 0;
        for (int playlistIndex = 0; playlistIndex < settings.playlistSize;
             playlistIndex = playlistIndex + 1) {
            if (!playedIndices[playlistIndex]) {
                availableIndices[availableCount] = playlistIndex;
                availableCount = availableCount + 1;
            }
        }
        if (!availableCount) {
            if (automatic && !settings.repeatEnabled) {
                return -1;
            }
            memset(playedIndices, 0, sizeof(playedIndices));
            playedIndices[settings.currentIndex] = true;
            for (int playlistIndex = 0; playlistIndex < settings.playlistSize;
                 playlistIndex = playlistIndex + 1) {
                if (playlistIndex != settings.currentIndex) {
                    availableIndices[availableCount] = playlistIndex;
                    availableCount = availableCount + 1;
                }
            }
        }
        randomState = randomState ^ (randomState << 13);
        randomState = randomState ^ (randomState >> 17);
        randomState = randomState ^ (randomState << 5);
        if (!randomState) {
            randomState = 0xa341316cu;
        }
        int chosenIndex;
        if (availableCount) {
            chosenIndex = availableIndices[randomState % unsigned(availableCount)];
        } else {
            chosenIndex = settings.currentIndex;
        }
        previousIndex = settings.currentIndex;
        expectedIndex = chosenIndex;
        playedIndices[chosenIndex] = true;
        return chosenIndex;
    }
};

// Time-based meter ballistics, independent of draws and display frame rate.
// Two stages soften attacks without a hard per-frame jump; peak markers hold
// briefly and then fall at a measured rate rather than one pixel per redraw.
struct SpectrumMotion {
    float envelope[SpectrumBarCount]{};
    float level[SpectrumBarCount]{};
    float peak[SpectrumBarCount]{};
    float peakHoldMs[SpectrumBarCount]{};
    uint32_t lastUpdateMs = 0;
    bool moving = false;

    void reset(uint32_t nowMs) {
        memset(envelope, 0, sizeof(envelope));
        memset(level, 0, sizeof(level));
        memset(peak, 0, sizeof(peak));
        memset(peakHoldMs, 0, sizeof(peakHoldMs));
        lastUpdateMs = nowMs;
        moving = false;
    }

    static float smoothingCoefficient(float stepMs, float timeConstantMs) {
        return 12.f * stepMs * timeConstantMs /
               (12.f * timeConstantMs * timeConstantMs + 6.f * stepMs * timeConstantMs +
                stepMs * stepMs);
    }

    void update(const float* input, bool playing, uint32_t nowMs) {
        uint32_t elapsedMs = nowMs - lastUpdateMs;
        if (elapsedMs < 10) {
            return;
        }
        lastUpdateMs = nowMs;
        // A USB screenshot can stall the shell: do not leap a whole second at once.
        if (elapsedMs > 100) {
            elapsedMs = 100;
        }
        moving = false;
        while (elapsedMs) {
            float stepMs;
            if (elapsedMs > 10) {
                stepMs = 10.f;
            } else {
                stepMs = float(elapsedMs);
            }
            elapsedMs = elapsedMs - uint32_t(stepMs);
            float attackFactor = smoothingCoefficient(stepMs, 45);
            float releaseFactor = smoothingCoefficient(stepMs, 180);
            float followFactor = smoothingCoefficient(stepMs, 25);
            for (int barIndex = 0; barIndex < SpectrumBarCount; barIndex = barIndex + 1) {
                float targetLevel;
                if (playing) {
                    targetLevel = input[barIndex];
                } else {
                    targetLevel = 0;
                }
                if (targetLevel < 0) {
                    targetLevel = 0;
                }
                if (targetLevel > 1) {
                    targetLevel = 1;
                }
                float envelopeFactor;
                if (targetLevel > envelope[barIndex]) {
                    envelopeFactor = attackFactor;
                } else {
                    envelopeFactor = releaseFactor;
                }
                envelope[barIndex] =
                    envelope[barIndex] + ((targetLevel - envelope[barIndex]) * envelopeFactor);
                level[barIndex] =
                    level[barIndex] + ((envelope[barIndex] - level[barIndex]) * followFactor);
                if (!targetLevel && level[barIndex] < .0005f) {
                    level[barIndex] = 0;
                    envelope[barIndex] = 0;
                }
                if (level[barIndex] >= peak[barIndex]) {
                    peak[barIndex] = level[barIndex];
                    peakHoldMs[barIndex] = 450;
                } else if (peakHoldMs[barIndex] > 0) {
                    peakHoldMs[barIndex] = peakHoldMs[barIndex] - stepMs;
                    if (peakHoldMs[barIndex] < 0) {
                        peakHoldMs[barIndex] = 0;
                    }
                } else {
                    peak[barIndex] = peak[barIndex] - (stepMs * .00045f);
                    if (peak[barIndex] < level[barIndex]) {
                        peak[barIndex] = level[barIndex];
                    }
                }
                if (fabsf(level[barIndex] - targetLevel) > .0005f ||
                    peak[barIndex] > level[barIndex] + .0005f) {
                    moving = true;
                }
            }
        }
    }
};

inline float spectrumLevel(float amplitude, float position) {
    if (amplitude <= 0) {
        return 0;
    }
    float adjustedAmplitude = sqrtf(amplitude) * 1.1f * (1.f + 1.15f * position);
    // Preserve weak treble and detail in louder notes without hard clipping.
    if (adjustedAmplitude <= .65f) {
        return adjustedAmplitude;
    }
    float excess = adjustedAmplitude - .65f;
    return .65f + .35f * excess / (.35f + excess);
}

// Actual PCM feeds both views. A Hann-window FFT rejects boundary leakage;
// the oscilloscope starts near a rising crossing to avoid unrelated phase jitter.
struct Analyzer {
    float realPart[TransformSize];
    float imaginaryPart[TransformSize];
    float windowWeights[TransformSize];

    // A perceptual spread gives the musical low/mid range more horizontal room.
    // Keep the range useful for compressed music instead of spending most bars
    // above its encoded cutoff. No duplicated/fabricated activity or noise floor.
    static float spectrumBin(float position, int sampleRateHz) {
        int effectiveSampleRateHz;
        if (sampleRateHz > 0) {
            effectiveSampleRateHz = sampleRateHz;
        } else {
            effectiveSampleRateHz = 44100;
        }
        float highestBin = 12000.f * TransformSize / effectiveSampleRateHz;
        if (highestBin > TransformSize / 2 - 1) {
            highestBin = TransformSize / 2 - 1;
        }
        if (highestBin < 2) {
            highestBin = 2;
        }
        return 1.f + (highestBin - 1.f) * position * position;
    }

    void initializeWindow() {
        for (int sampleIndex = 0; sampleIndex < TransformSize; sampleIndex = sampleIndex + 1) {
            windowWeights[sampleIndex] =
                .5f - .5f * cosf(6.28318530718f * sampleIndex / (TransformSize - 1));
        }
    }

    void analyze(const int16_t* pcmSamples, int sampleCount, int channelCount,
                 Visual& visualization, int sampleRateHz = 44100) {
        float signalEnergy = 0;
        float peakAmplitude = 0;
        for (int sampleIndex = 0; sampleIndex < sampleCount; sampleIndex = sampleIndex + 1) {
            float sampleValue = pcmSamples[sampleIndex * channelCount] / 32768.f;
            signalEnergy = signalEnergy + (sampleValue * sampleValue);
            if (fabsf(sampleValue) > peakAmplitude) {
                peakAmplitude = fabsf(sampleValue);
            }
        }
        int normalizationCount;
        if (sampleCount) {
            normalizationCount = sampleCount;
        } else {
            normalizationCount = 1;
        }
        visualization.rootMeanSquare = sqrtf(signalEnergy / normalizationCount);
        visualization.peakAmplitude = peakAmplitude;

        int risingCrossing = 0;
        for (int sampleIndex = 1; sampleIndex < sampleCount / 3; sampleIndex = sampleIndex + 1) {
            if (pcmSamples[(sampleIndex - 1) * channelCount] <= 0 &&
                pcmSamples[sampleIndex * channelCount] > 0) {
                risingCrossing = sampleIndex;
                break;
            }
        }
        for (int pointIndex = 0; pointIndex < WaveformPointCount; pointIndex = pointIndex + 1) {
            int sourceIndex = risingCrossing + pointIndex * (sampleCount / 2) / WaveformPointCount;
            if (sourceIndex >= sampleCount) {
                sourceIndex = sampleCount - 1;
            }
            visualization.leftWaveform[pointIndex] =
                pcmSamples[sourceIndex * channelCount] / 32768.f;
            visualization.rightWaveform[pointIndex] =
                pcmSamples[sourceIndex * channelCount + channelCount - 1] / 32768.f;
        }

        for (int transformIndex = 0; transformIndex < TransformSize;
             transformIndex = transformIndex + 1) {
            int sourceIndex;
            if (sampleCount >= TransformSize) {
                sourceIndex = transformIndex;
            } else {
                sourceIndex = transformIndex * sampleCount / TransformSize;
            }
            float channelSum = 0;
            for (int channelIndex = 0; channelIndex < channelCount;
                 channelIndex = channelIndex + 1) {
                channelSum =
                    channelSum + (pcmSamples[sourceIndex * channelCount + channelIndex] / 32768.f);
            }
            realPart[transformIndex] = channelSum / channelCount * windowWeights[transformIndex];
            imaginaryPart[transformIndex] = 0;
        }

        // Reorder samples by reversed index bits before the in-place FFT stages.
        int reversedIndex = 0;
        for (int transformIndex = 1; transformIndex < TransformSize;
             transformIndex = transformIndex + 1) {
            int bitMask = TransformSize >> 1;
            for (; reversedIndex & bitMask; bitMask = bitMask >> 1) {
                reversedIndex = reversedIndex ^ bitMask;
            }
            reversedIndex = reversedIndex ^ bitMask;
            if (transformIndex < reversedIndex) {
                float previousValue = realPart[transformIndex];
                realPart[transformIndex] = realPart[reversedIndex];
                realPart[reversedIndex] = previousValue;
            }
        }

        for (int blockLength = 2; blockLength <= TransformSize; blockLength = blockLength << 1) {
            float rotationAngle = -6.28318530718f / blockLength;
            float rotationReal = cosf(rotationAngle);
            float rotationImaginary = sinf(rotationAngle);
            for (int blockStart = 0; blockStart < TransformSize;
                 blockStart = blockStart + blockLength) {
                float phaseReal = 1;
                float phaseImaginary = 0;
                for (int pairOffset = 0; pairOffset < blockLength / 2;
                     pairOffset = pairOffset + 1) {
                    int firstIndex = blockStart + pairOffset;
                    int secondIndex = firstIndex + blockLength / 2;
                    float rotatedReal = phaseReal * realPart[secondIndex] -
                                        phaseImaginary * imaginaryPart[secondIndex];
                    float rotatedImaginary = phaseReal * imaginaryPart[secondIndex] +
                                             phaseImaginary * realPart[secondIndex];
                    realPart[secondIndex] = realPart[firstIndex] - rotatedReal;
                    imaginaryPart[secondIndex] = imaginaryPart[firstIndex] - rotatedImaginary;
                    realPart[firstIndex] = realPart[firstIndex] + rotatedReal;
                    imaginaryPart[firstIndex] = imaginaryPart[firstIndex] + rotatedImaginary;
                    float updatedReal =
                        phaseReal * rotationReal - phaseImaginary * rotationImaginary;
                    phaseImaginary = phaseReal * rotationImaginary + phaseImaginary * rotationReal;
                    phaseReal = updatedReal;
                }
            }
        }

        // FFT magnitude is computed once. Resample it into display bands using
        // interpolation plus peak pooling, so narrow treble transients are not
        // dropped between sampled bins. A gentle tilt exposes quieter harmonics.
        for (int binIndex = 0; binIndex < TransformSize / 2; binIndex = binIndex + 1) {
            realPart[binIndex] = sqrtf(realPart[binIndex] * realPart[binIndex] +
                                       imaginaryPart[binIndex] * imaginaryPart[binIndex]) *
                                 (4.f / TransformSize);
        }

        for (int barIndex = 0; barIndex < SpectrumBarCount; barIndex = barIndex + 1) {
            float barPosition = float(barIndex) / (SpectrumBarCount - 1);
            float centerBin = spectrumBin(barPosition, sampleRateHz);
            int lowerBin = int(centerBin);
            float fraction = centerBin - lowerBin;
            int upperBin;
            if (lowerBin < TransformSize / 2 - 1) {
                upperBin = lowerBin + 1;
            } else {
                upperBin = lowerBin;
            }
            float amplitude = realPart[lowerBin] * (1 - fraction) + realPart[upperBin] * fraction;
            float lowerPosition;
            if (barIndex) {
                lowerPosition = float(barIndex - .5f) / (SpectrumBarCount - 1);
            } else {
                lowerPosition = 0;
            }
            float firstBin = spectrumBin(lowerPosition, sampleRateHz);
            float upperPosition;
            if (barIndex < SpectrumBarCount - 1) {
                upperPosition = float(barIndex + .5f) / (SpectrumBarCount - 1);
            } else {
                upperPosition = 1;
            }
            float lastBin = spectrumBin(upperPosition, sampleRateHz);
            for (int candidateBin = int(firstBin) + 1;
                 candidateBin <= int(lastBin) && candidateBin < TransformSize / 2;
                 candidateBin = candidateBin + 1) {
                if (realPart[candidateBin] > amplitude) {
                    amplitude = realPart[candidateBin];
                }
            }
            visualization.spectrum[barIndex] = spectrumLevel(amplitude, barPosition);
        }
    }
};
} // namespace ultraMp3
