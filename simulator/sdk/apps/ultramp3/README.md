# UltraMP3 · 0.1.10

The ESP32-S3 app decodes MP3 frames for spectrum and oscilloscope views. It supports touch controls, playlists, skins and saved preferences. This build has no audio output.

Build with `python tools/faz_build.py ultramp3`. The app ID is `ro.interfaz.ultramp3`. A compatible installation needs `art.bin`, `library.bin` and the matching track and seek files under `music/`. The Winamp skin uses `winamp.bin`. Supply these locally. The SDK includes the [minimp3 decoder](vendor/README.md) and excludes all tracks and skin packs.

See the [SDK guide](../../README.md) for packaging and verification.
