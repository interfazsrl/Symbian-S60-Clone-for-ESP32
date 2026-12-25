# minimp3

Source: https://github.com/lieff/minimp3

Revision: `142823796ab8efa55e1bf11406028f3be77ecceb`

Upstream `minimp3.h` SHA256:
`f9592be69e8b94044e9da6f45f993c9708000abae38cf6f44b70c699de55b509`

The CC0 license is retained in `LICENSE`. This application defines
`MINIMP3_NO_SIMD` and `MINIMP3_ONLY_MP3`.

One local change makes `mp3dec_scratch_t scratch` static, rather than automatic,
to fit the ESP32 worker stack. Consequently this decoder translation unit is
not reentrant. Exactly one worker calls it; it is joined before seeking,
switching tracks or unloading the native module. Decoder state and buffers are
owned by the app. No audio hardware backend is linked.
