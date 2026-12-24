#pragma once
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include <Preferences.h>
#include <nvs_flash.h>
#include <esp_ota_ops.h>
#include <esp_image_format.h>
#include <mbedtls/sha256.h>
#include "hardware/loader_contract.h"

struct FirmwareEntry {
    String folder;
    String id;
    String name;
    String version;
    String sha;
    String error;
    uint32_t size = 0;
    int slot = -1;
    bool compatible = false;
};

class LoaderStorage {
  public:
    using ProgressCallback = void (*)(const char* phase, int percent);

    static constexpr int slotCount = 2;
    static constexpr int maxEntries = 66;

    FirmwareEntry entries[maxEntries];
    int count = 0;
    bool mounted = false;
    bool layout = false;
    String error;
    Preferences meta;
    bool metaReady = false;
    const esp_partition_t* slots[slotCount]{};
    const esp_partition_t* request = nullptr;
    bool slotGood[slotCount]{};
    bool holdOnce = false;
    bool previousBootFailed = false;

    // Share this buffer across the sequential passes to keep the loop task's stack small.
    uint8_t ioBuffer[4096]{};

    static bool isValidPackageId(const String& packageId) {
        if (packageId.length() == 0 || packageId.length() > 64) {
            return false;
        }
        for (char character : packageId) {
            if (!isalnum(static_cast<unsigned char>(character)) && character != '-' &&
                character != '_') {
                return false;
            }
        }
        return true;
    }

    bool begin() {
        const auto* factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP,
                                                       ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
        request = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, esp_partition_subtype_t(0x40),
                                           "ifzboot");
        layout = factory && factory->address == IFZ_FACTORY_OFFSET &&
                 factory->size == IFZ_FACTORY_SIZE && request &&
                 request->address == IFZ_REQUEST_OFFSET && request->size == IFZ_REQUEST_SIZE;

        for (int slot = 0; slot < slotCount; slot = slot + 1) {
            const auto subtype = esp_partition_subtype_t(ESP_PARTITION_SUBTYPE_APP_OTA_0 + slot);
            slots[slot] = esp_partition_find_first(ESP_PARTITION_TYPE_APP, subtype, nullptr);
            layout = layout && slots[slot] &&
                     ifz_slot_valid(slot, slots[slot]->address, slots[slot]->size);
        }
        const auto* running = esp_ota_get_running_partition();
        layout = layout && running && running->address == IFZ_FACTORY_OFFSET;

        // Keep the loader's boot flags separate from the S60 and radio settings.
        if (layout) {
            const esp_err_t result = nvs_flash_init_partition("ifzmeta");
            metaReady = result == ESP_OK && meta.begin("loader", false, "ifzmeta");
            if (metaReady) {
                holdOnce = meta.getBool("holdOnce", false);
                previousBootFailed = meta.getBool("pending", false);
                meta.remove("holdOnce");
            }
        }
        return layout;
    }

    bool verifySlot(int slot) {
        if (!layout || slot < 0 || slot >= slotCount) {
            return false;
        }
        esp_partition_pos_t position{slots[slot]->address, slots[slot]->size};
        esp_image_metadata_t image{};
        return esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &position, &image) == ESP_OK;
    }

    bool slotDigest(int slot, uint32_t& size, String& digest) {
        if (!verifySlot(slot)) {
            return false;
        }
        esp_partition_pos_t position{slots[slot]->address, slots[slot]->size};
        esp_image_metadata_t image{};
        if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &position, &image) != ESP_OK) {
            return false;
        }
        size = image.image_len;

        mbedtls_sha256_context context;
        mbedtls_sha256_init(&context);
        bool success = mbedtls_sha256_starts(&context, 0) == 0;
        uint32_t offset = 0;
        while (success && offset < size) {
            const size_t chunkSize = min(uint32_t(sizeof(ioBuffer)), size - offset);
            success = esp_partition_read(slots[slot], offset, ioBuffer, chunkSize) == ESP_OK &&
                      mbedtls_sha256_update(&context, ioBuffer, chunkSize) == 0;
            offset = offset + chunkSize;
            delay(1);
        }
        uint8_t hash[32];
        success = success && mbedtls_sha256_finish(&context, hash) == 0;
        mbedtls_sha256_free(&context);
        if (success) {
            char hexadecimal[65];
            formatDigest(hash, hexadecimal);
            digest = hexadecimal;
        }
        return success;
    }

    bool hashFile(File& file, uint8_t hash[32], ProgressCallback progress) {
        mbedtls_sha256_context context;
        mbedtls_sha256_init(&context);
        bool success = mbedtls_sha256_starts(&context, 0) == 0;
        uint32_t bytesRead = 0;
        const uint32_t totalBytes = file.size();

        while (success && bytesRead < totalBytes) {
            const size_t chunkSize =
                file.read(ioBuffer, min(uint32_t(sizeof(ioBuffer)), totalBytes - bytesRead));
            if (chunkSize == 0) {
                success = false;
                break;
            }
            success = mbedtls_sha256_update(&context, ioBuffer, chunkSize) == 0;
            bytesRead = bytesRead + chunkSize;
            if (progress) {
                progress("Checking package", int(uint64_t(bytesRead) * 100 / totalBytes));
            }
            delay(1);
        }

        success = success && mbedtls_sha256_finish(&context, hash) == 0;
        mbedtls_sha256_free(&context);
        return success;
    }

    bool exportSlot(int slot, const String& id, const String& name, ProgressCallback progress) {
        error = "";
        if (!mounted || !isValidPackageId(id) || name.length() == 0 || name.length() > 48) {
            error = "Card unavailable or invalid OS name";
            return false;
        }
        uint32_t size = 0;
        String digest;
        if (!slotDigest(slot, size, digest)) {
            error = "Installed OS did not verify";
            return false;
        }

        esp_app_desc_t description{};
        esp_ota_get_partition_description(slots[slot], &description);
        const String folder = "/Interfaz/Firmware/" + id;
        SD_MMC.mkdir("/Interfaz");
        SD_MMC.mkdir("/Interfaz/Firmware");
        SD_MMC.mkdir(folder);

        if (SD_MMC.exists(folder + "/app.bin")) {
            if (!matchesImage(folder + "/app.bin", size, digest)) {
                error = "A different app.bin already exists";
                return false;
            }
        } else if (!saveSlotImage(slot, folder, size, digest, progress)) {
            error = "Card export did not verify";
            return false;
        }

        JsonDocument manifest;
        manifest["format"] = "interfaz-firmware";
        manifest["schema"] = 1;
        manifest["id"] = id;
        manifest["name"] = name;
        manifest["version"] = description.version;
        manifest["target"] = IFZ_BOARD_ID;
        manifest["layout"] = IFZ_LAYOUT_ID;
        manifest["file"] = "app.bin";
        manifest["size"] = size;
        manifest["sha256"] = digest;

        if (SD_MMC.exists(folder + "/manifest.json")) {
            File file = SD_MMC.open(folder + "/manifest.json");
            JsonDocument existing;
            const bool matches = !deserializeJson(existing, file) && existing["sha256"] == digest &&
                                 existing["size"] == size && existing["name"] == name &&
                                 existing["target"] == IFZ_BOARD_ID &&
                                 existing["layout"] == IFZ_LAYOUT_ID;
            file.close();
            if (!matches) {
                error = "An existing manifest differs";
                return false;
            }
        } else {
            File file = SD_MMC.open(folder + "/manifest.part", FILE_WRITE);
            size_t bytesWritten = 0;
            if (file) {
                bytesWritten = serializeJson(manifest, file);
            }
            file.flush();
            file.close();
            if (bytesWritten != measureJson(manifest) ||
                !SD_MMC.rename(folder + "/manifest.part", folder + "/manifest.json")) {
                error = "Cannot save firmware manifest";
                return false;
            }
        }

        if (metaReady) {
            const String suffix = String(slot);
            meta.putString(("name" + suffix).c_str(), name);
            meta.putString(("id" + suffix).c_str(), id);
            meta.putString(("ver" + suffix).c_str(), description.version);
        }
        Serial.printf("LOADER_EXPORTED slot=%d path=%s size=%lu sha256=%s\n", slot, folder.c_str(),
                      static_cast<unsigned long>(size), digest.c_str());
        return true;
    }

    int preferred() {
        String lastOs;
        if (metaReady) {
            lastOs = meta.getString("lastOs", "");
        }
        for (int index = 0; index < count; index = index + 1) {
            if (entries[index].compatible && entries[index].id == lastOs && lastOs.length() != 0) {
                return index;
            }
        }
        for (int index = 0; index < count; index = index + 1) {
            if (entries[index].compatible) {
                return index;
            }
        }
        return -1;
    }

    void scan() {
        count = 0;
        error = "";
        for (int slot = 0; slot < slotCount; slot = slot + 1) {
            slotGood[slot] = verifySlot(slot);
            if (slotGood[slot]) {
                addInstalledFirmware(slot);
            }
        }
        if (!mounted) {
            return;
        }

        File root = SD_MMC.open("/Interfaz/Firmware");
        if (!root || !root.isDirectory()) {
            root.close();
            return;
        }
        for (File folder = root.openNextFile(); folder; folder = root.openNextFile()) {
            if (count >= maxEntries) {
                folder.close();
                break;
            }
            if (!folder.isDirectory()) {
                folder.close();
                continue;
            }

            String folderName = folder.name();
            const int slash = folderName.lastIndexOf('/');
            if (slash >= 0) {
                folderName = folderName.substring(slash + 1);
            }
            folder.close();
            if (isValidPackageId(folderName)) {
                addCardPackage(folderName);
            }
        }
        root.close();
    }

    bool install(const FirmwareEntry& entry, int slot, ProgressCallback progress) {
        error = "";
        if (!layout || !mounted || slot < 0 || slot >= slotCount || !entry.compatible ||
            entry.slot >= 0) {
            error = "Invalid installation target";
            return false;
        }
        File file = SD_MMC.open(entry.folder + "/app.bin");
        if (!file || file.size() != entry.size) {
            error = "Missing or incomplete app.bin";
            return false;
        }

        // Verify the whole file before changing either the flash image or its labels.
        uint8_t hash[32];
        char digest[65];
        if (!hasValidAppHeader(file) || !hashFile(file, hash, progress)) {
            file.close();
            error = "Invalid ESP32-S3 application";
            return false;
        }
        formatDigest(hash, digest);
        if (entry.sha != digest) {
            file.close();
            error = "SHA-256 mismatch; nothing written";
            return false;
        }

        // If power fails during installation, a new image must never inherit the old name.
        if (metaReady) {
            const String suffix = String(slot);
            meta.remove(("name" + suffix).c_str());
            meta.remove(("ver" + suffix).c_str());
            meta.remove(("id" + suffix).c_str());
        }
        file.seek(0);
        esp_ota_handle_t handle = 0;
        esp_err_t result = esp_ota_begin(slots[slot], entry.size, &handle);
        if (result != ESP_OK) {
            file.close();
            error = String("Cannot begin: ") + esp_err_to_name(result);
            return false;
        }
        slotGood[slot] = false;
        if (!writeAndVerifyImage(file, handle, entry, progress)) {
            esp_ota_abort(handle);
            esp_partition_erase_range(slots[slot], 0, 4096);
            error = "Installation interrupted; loader retained";
            return false;
        }
        result = esp_ota_end(handle);
        if (result != ESP_OK || !verifySlot(slot)) {
            esp_partition_erase_range(slots[slot], 0, 4096);
            error = "Installed image did not verify";
            return false;
        }

        slotGood[slot] = true;
        if (metaReady) {
            const String suffix = String(slot);
            meta.putString(("name" + suffix).c_str(), entry.name);
            meta.putString(("ver" + suffix).c_str(), entry.version);
            meta.putString(("id" + suffix).c_str(), entry.id);
        }
        return true;
    }

    bool start(int slot) {
        error = "";
        if (!layout || slot < 0 || slot >= slotCount || !verifySlot(slot)) {
            error = "Firmware verification failed";
            return false;
        }
        IfzBootRequest bootRequest{
            IFZ_BOOT_MAGIC, IFZ_LAYOUT_VERSION, uint32_t(slot), esp_random(), 0, IFZ_BOOT_ARMED};
        bootRequest.checksum = ifz_request_checksum(&bootRequest);

        // Write the armed marker last. Interrupted preparation returns to the loader.
        const size_t markerOffset = offsetof(IfzBootRequest, armed);
        esp_err_t status = esp_partition_erase_range(request, 0, IFZ_REQUEST_SIZE);
        if (status == ESP_OK) {
            status = esp_partition_write(request, 0, &bootRequest, markerOffset);
        }
        if (status == ESP_OK) {
            status = esp_partition_write(request, markerOffset, &bootRequest.armed,
                                         sizeof(bootRequest.armed));
        }
        IfzBootRequest storedRequest{};
        if (status != ESP_OK ||
            esp_partition_read(request, 0, &storedRequest, sizeof(storedRequest)) != ESP_OK ||
            memcmp(&bootRequest, &storedRequest, sizeof(bootRequest)) != 0 ||
            !ifz_request_valid(&storedRequest)) {
            error = "Could not prepare boot request";
            return false;
        }
        if (metaReady) {
            for (int index = 0; index < count; index = index + 1) {
                if (entries[index].slot == slot) {
                    meta.putString("lastOs", entries[index].id);
                }
            }
            meta.putBool("pending", true);
        }
        Serial.printf("LOADER_START slot=%d\n", slot);
        Serial.flush();
        esp_restart();
        return true;
    }

  private:
    static void formatDigest(const uint8_t hash[32], char hexadecimal[65]) {
        for (int index = 0; index < 32; index = index + 1) {
            snprintf(hexadecimal + index * 2, 3, "%02x", hash[index]);
        }
    }

    bool matchesImage(const String& path, uint32_t size, const String& digest) {
        File file = SD_MMC.open(path);
        uint8_t hash[32];
        const bool success = file && file.size() == size && hashFile(file, hash, nullptr);
        file.close();
        if (!success) {
            return false;
        }
        char hexadecimal[65];
        formatDigest(hash, hexadecimal);
        return digest == hexadecimal;
    }

    bool saveSlotImage(int slot, const String& folder, uint32_t size, const String& digest,
                       ProgressCallback progress) {
        const String temporaryPath = folder + "/app.part";
        File file = SD_MMC.open(temporaryPath, FILE_WRITE);
        bool success = bool(file);
        uint32_t offset = 0;
        while (success && offset < size) {
            const size_t chunkSize = min(uint32_t(sizeof(ioBuffer)), size - offset);
            success = esp_partition_read(slots[slot], offset, ioBuffer, chunkSize) == ESP_OK &&
                      file.write(ioBuffer, chunkSize) == chunkSize;
            offset = offset + chunkSize;
            if (progress) {
                progress("Saving OS to microSD", int(uint64_t(offset) * 100 / size));
            }
            delay(1);
        }
        file.flush();
        file.close();

        // Publish the image only after reading it back from the card.
        return success && matchesImage(temporaryPath, size, digest) &&
               SD_MMC.rename(temporaryPath, folder + "/app.bin");
    }

    void addInstalledFirmware(int slot) {
        FirmwareEntry& entry = entries[count];
        count = count + 1;
        entry = {};
        entry.slot = slot;
        entry.compatible = true;

        esp_app_desc_t description{};
        esp_ota_get_partition_description(slots[slot], &description);
        const String suffix = String(slot);
        if (metaReady) {
            entry.name = meta.getString(("name" + suffix).c_str(), "");
            entry.version = meta.getString(("ver" + suffix).c_str(), "");
        }
        if (entry.name.length() == 0) {
            if (strcmp(description.project_name, "S60Simulator") == 0) {
                entry.name = "Interfaz S60";
            } else if (description.project_name[0] != '\0') {
                entry.name = description.project_name;
            } else {
                entry.name = "Installed firmware";
            }
        }
        if (entry.version.length() == 0) {
            entry.version = description.version;
        }
        if (metaReady) {
            entry.id = meta.getString(("id" + suffix).c_str(), String(description.project_name));
        } else {
            entry.id = description.project_name;
        }
        slotDigest(slot, entry.size, entry.sha);
    }

    static void readPackageIdentity(JsonDocument& manifest, const String& folderName,
                                    FirmwareEntry& entry) {
        entry.id = manifest["id"] | "";
        entry.name = manifest["name"] | folderName;
        entry.version = manifest["version"] | "";
        entry.sha = manifest["sha256"] | "";
        entry.size = manifest["size"] | 0u;

        if (entry.name.length() == 0 || entry.version.length() == 0 || entry.name.length() > 48 ||
            entry.version.length() > 24 || !isValidPackageId(entry.id)) {
            entry.error = "Invalid package identity";
        } else if (manifest["format"] != "interfaz-firmware" || manifest["schema"] != 1 ||
                   manifest["target"] != IFZ_BOARD_ID || manifest["layout"] != IFZ_LAYOUT_ID ||
                   manifest["file"] != "app.bin") {
            entry.error = "Incompatible board or layout";
        } else if (entry.size == 0 || entry.size > IFZ_SLOT_SIZE || entry.sha.length() != 64) {
            entry.error = "Invalid size or checksum";
        } else {
            for (char character : entry.sha) {
                if (!isxdigit(static_cast<unsigned char>(character))) {
                    entry.error = "Invalid checksum";
                }
            }
        }
        entry.sha.toLowerCase();
        entry.compatible = entry.error.length() == 0;
    }

    void addCardPackage(const String& folderName) {
        FirmwareEntry entry;
        entry.folder = "/Interfaz/Firmware/" + folderName;
        entry.name = folderName;
        File file = SD_MMC.open(entry.folder + "/manifest.json");
        if (!file || file.size() > 4096) {
            file.close();
            return;
        }

        JsonDocument manifest;
        const auto parseError = deserializeJson(manifest, file);
        file.close();
        if (parseError) {
            entry.error = "Invalid manifest";
        } else {
            readPackageIdentity(manifest, folderName, entry);
        }

        // A matching card package supplies the labels for an existing installed slot.
        if (entry.compatible) {
            for (int index = 0; index < count; index = index + 1) {
                FirmwareEntry& installed = entries[index];
                if (installed.slot >= 0 && installed.size == entry.size &&
                    installed.sha == entry.sha) {
                    const int slot = installed.slot;
                    installed = entry;
                    installed.slot = slot;
                    return;
                }
            }
        }
        entries[count] = entry;
        count = count + 1;
    }

    static bool hasValidAppHeader(File& file) {
        esp_image_header_t header{};
        bool valid =
            file.read(reinterpret_cast<uint8_t*>(&header), sizeof(header)) == sizeof(header) &&
            header.magic == ESP_IMAGE_HEADER_MAGIC && header.chip_id == ESP_CHIP_ID_ESP32S3;

        // The first segment starts with the application descriptor.
        uint32_t descriptorMagic = 0;
        file.seek(32);
        valid = valid &&
                file.read(reinterpret_cast<uint8_t*>(&descriptorMagic), sizeof(descriptorMagic)) ==
                    sizeof(descriptorMagic) &&
                descriptorMagic == ESP_APP_DESC_MAGIC_WORD;
        file.seek(0);
        return valid;
    }

    bool writeAndVerifyImage(File& file, esp_ota_handle_t handle, const FirmwareEntry& entry,
                             ProgressCallback progress) {
        // Hash again while writing to detect a changed card after the initial verification.
        mbedtls_sha256_context context;
        mbedtls_sha256_init(&context);
        bool success = mbedtls_sha256_starts(&context, 0) == 0;
        uint32_t offset = 0;
        while (success && offset < entry.size) {
            const size_t chunkSize =
                file.read(ioBuffer, min(uint32_t(sizeof(ioBuffer)), entry.size - offset));
            if (chunkSize == 0 || mbedtls_sha256_update(&context, ioBuffer, chunkSize) != 0) {
                success = false;
                break;
            }
            success = esp_ota_write(handle, ioBuffer, chunkSize) == ESP_OK;
            offset = offset + chunkSize;
            if (progress) {
                progress("Installing firmware", int(uint64_t(offset) * 100 / entry.size));
            }
            delay(1);
        }

        uint8_t hash[32];
        if (mbedtls_sha256_finish(&context, hash) != 0) {
            success = false;
        }
        mbedtls_sha256_free(&context);
        file.close();
        if (!success || offset != entry.size) {
            return false;
        }
        char digest[65];
        formatDigest(hash, digest);
        return entry.sha == digest;
    }
};
