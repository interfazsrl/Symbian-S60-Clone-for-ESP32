# Build from source

Install Python 3.11 or newer, Arduino CLI, Arduino ESP32 3.3.4, LovyanGFX 1.2.19 and ArduinoJson 7.1.0. Run from the repository root.

```sh
python tools/build.py N95-8GB
python tools/build.py N95-1
python tools/build.py N70
python tools/build.py loader
python tools/build.py wroom
```

Images go to `build/<component>/images/`. Keep the [custom bootloader and partition table](hardware.md) on the S3. Use only its app images for profile updates.

To make a loader package from a phone build, run `python tools/package_phone.py N70`, substituting the desired profile. Copy the contents of `build/card/` and `card/` to the card root.

To rebuild the S3 boot stage, use ESP-IDF 5.5 with CMake and Ninja. Set `INTERFAZ_IDF` to the SDK root, `INTERFAZ_IDF_ENV` to the IDF Python environment and `INTERFAZ_XTENSA_BIN` to the compiler directory. Run `python tools/build_bootloader.py`.

## Applications

Build [Asphalt 4, Snakes or UltraMP3](../simulator/sdk/README.md) independently of the phone firmware. Run `python tools/faz_build.py ultramp3` from the repository root, substituting `asphalt4` or `snakes` as needed. The SDK release archive also contains prebuilt modules.

## Native Paint example

Use the Xtensa S3 GCC toolchain supplied with Arduino ESP32. Outside the default Windows install, set `FAZ_XTENSA_CXX` to the full path of the Xtensa S3 C++ compiler. Keep its strip and nm tools alongside it.

```sh
python tools/faz_build.py paint
python tools/faz_package.py example paint --version 0.1.2 --output build/NativePaint-0.1.2.faz
python tools/faz_package.py verify build/NativePaint-0.1.2.faz
```

[Installation and removal](packages.md)
