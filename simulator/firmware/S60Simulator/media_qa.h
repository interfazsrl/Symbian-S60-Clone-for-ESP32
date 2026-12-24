#pragma once

// Explicit USB-only QA fixture; never overwrite a pre-existing file.
// Files are removable only when their private JUNK chunk matches our signature.
inline void mediaQa(bool create) {
    const char* paths[] = {"/Interfaz-media-QA-A.wav", "/Interfaz-media-QA-B.wav"};
    const char signature[] = "Interfaz media QA 044";
    for (int index = 0; index < 2; index = index + 1) {
        int durationSeconds;
        if (index) {
            durationSeconds = 90;
        } else {
            durationSeconds = 60;
        }
        uint32_t bytes = durationSeconds * 8000;
        uint8_t header[76]{};
        auto put = [&](int byteOffset, uint32_t number) {
            for (int innerIndex = 0; innerIndex < 4; innerIndex = innerIndex + 1) {
                header[byteOffset + innerIndex] = (number >> (8 * innerIndex)) & 255;
            }
        };
        memcpy(header, "RIFF", 4);
        put(4, bytes + 68);
        memcpy(header + 8, "WAVEJUNK", 8);
        put(16, 24);
        memcpy(header + 20, signature, sizeof(signature));
        memcpy(header + 44, "fmt ", 4);
        put(48, 16);
        header[52] = 1;
        header[54] = 1;
        put(56, 8000);
        put(60, 8000);
        header[64] = 1;
        header[66] = 8;
        memcpy(header + 68, "data", 4);
        put(72, bytes);
        if (create) {
            if (SD_MMC.exists(paths[index])) {
                Serial.println("MEDIA_QA exists; preserved");
                continue;
            }
            File file = SD_MMC.open(paths[index], FILE_WRITE);
            bool ok = file && file.write(header, sizeof(header)) == sizeof(header);
            uint8_t silence[256];
            memset(silence, 128, sizeof(silence));
            for (uint32_t bytesWritten = 0; ok && bytesWritten < bytes;
                 bytesWritten = bytesWritten + sizeof(silence)) {
                size_t count = min(uint32_t(sizeof(silence)), bytes - bytesWritten);
                ok = file.write(silence, count) == count;
            }
            file.close();
            Serial.printf("MEDIA_QA created=%d %s\n", ok, paths[index]);
        } else {
            File file = SD_MMC.open(paths[index]);
            uint8_t actual[76];
            bool owned = file && file.size() == bytes + sizeof(header) &&
                         file.read(actual, sizeof(actual)) == sizeof(actual) &&
                         !memcmp(actual, header, sizeof(header));
            file.close();
            Serial.printf("MEDIA_QA removed=%d %s\n", owned && SD_MMC.remove(paths[index]),
                          paths[index]);
        }
    }
}
