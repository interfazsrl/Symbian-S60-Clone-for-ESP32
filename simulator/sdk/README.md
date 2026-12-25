# ESP32-S3 application SDK

Build native apps for N95 8GB, N95 classic and N70. Each app runs on the S3 through [FAZ ABI 1](include/faz_api.h). The WROOM firmware does not load apps.

| Source | Version | Resources |
| --- | --- | --- |
| [Asphalt 4](apps/asphalt4/) | 0.6.3 | Scene, artwork and car tuning |
| [Snakes](apps/snakes/) | 0.1.2 | Game resource pack |
| [UltraMP3](apps/ultramp3/) | 0.1.10 | Skin data and an indexed local music library |
| [Native Paint](examples/paint/main.c) | 0.1.2 | None |

The release SDK archive includes the first three compiled modules in `modules/<app>/main.elf`. Each `imports.txt` lists the symbols provided by the host. Game data, skin packs, music and other audio files are excluded.

## Build

Use Python 3.11 or newer and the Xtensa ESP32-S3 GCC 14.2 toolchain from Arduino ESP32 3.3.4. Set `FAZ_XTENSA_CXX` to the full path of `xtensa-esp32s3-elf-g++` outside the default Windows installation. Keep `strip` and `nm` from the same toolchain beside the compiler.

Run these commands from the repository root or the extracted SDK root.

```sh
python tools/faz_build.py asphalt4
python tools/faz_build.py snakes
python tools/faz_build.py ultramp3
python tools/faz_build.py paint
```

Each build writes `build/faz/<app>/main.elf` and `imports.txt`. For your own application, pass `python tools/faz_build.py myapp --source path/to/source`. Provide `main.cpp` or `main.c` and include `faz_api.h`. Both entry files compile as C++17.

## Try Native Paint

```sh
python tools/faz_package.py example paint --version 0.1.2 --output build/NativePaint-0.1.2.faz
python tools/faz_package.py verify build/NativePaint-0.1.2.faz
```

Copy the verified `.faz` to `/Interfaz/Packages/` on the card and open it in X-plore. Only install trusted code. A standalone `.elf` cannot be installed directly.

## Package an app with your own resources

Use a clean staging directory containing `manifest.json`, `code/main.elf` and only the resources you intend to install. If you already have a compatible package, unpack a local copy and replace its `code/main.elf`. Keep the app ID, paths and resource formats unchanged. For a new app, start with this manifest and choose a unique lowercase ID.

```json
{
    "format": "interfaz.faz",
    "schema": 1,
    "product": "esp32-s60",
    "id": "org.example.myapp",
    "version": "1.0.0",
    "name": "My app",
    "type": "app",
    "screen": [240, 320],
    "runtime": {
        "name": "native-xtensa-s3-v1",
        "api": 1,
        "entry": "code/main.elf"
    }
}
```

Use `"type": "game"` for games. Output must be outside the staging folder. Choose a new filename on each run. The tool calculates file sizes and hashes. Verification checks the archive and ELF format. It cannot determine whether your game data or artwork is compatible.

```sh
python tools/faz_package.py pack staging --output MyApp-1.0.0.faz
python tools/faz_package.py verify MyApp-1.0.0.faz
```

## Host contract

Export `extern "C" int app_main(int, char**)`, validate `FazLaunch` and populate `FazApp`. Use the host API for input, the 240 × 320 RGB565 framebuffer and files. Area 0 holds installed read-only resources. Area 1 holds writable settings and saves. Keep `tick` responsive. Stop all render workers in `destroy` before unloading. Uninstalling an app removes its installed files and private data. The original package remains on the card.
