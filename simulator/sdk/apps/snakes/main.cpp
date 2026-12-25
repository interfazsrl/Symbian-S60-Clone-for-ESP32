#include "platform.h"
#include "snakes_app.h"
// Instantiate the selected toolchain STL inside the module, never in the host.
template class std::basic_string<char>;

void* operator new(size_t byteCount) {
    void* memory = host->allocate(byteCount, 0);
    if (!memory) {
        abort();
    }
    return memory;
}

void operator delete(void* memory) noexcept {
    host->release(memory);
}

void operator delete(void* memory, size_t) noexcept {
    host->release(memory);
}

namespace std {
void __throw_bad_alloc() {
    abort();
}

void __throw_bad_array_new_length() {
    abort();
}

void __throw_logic_error(const char*) {
    abort();
}

void __throw_length_error(const char*) {
    abort();
}

void __throw_out_of_range_fmt(const char*, ...) {
    abort();
}
} // namespace std

static int begin(void* context) {
    auto* application = (SnakesApp*)context;
    application->begin(true);
    return application->loaded();
}

static int tick(void* context, uint32_t nowMs, int foreground, uint16_t heldKeys) {
    return ((SnakesApp*)context)->tick(nowMs, foreground, heldKeys);
}

static void key(void* context, int keyCode, int repeating) {
    ((SnakesApp*)context)->key(keyCode, repeating);
}

static void tap(void* context, int touchX, int touchY) {
    ((SnakesApp*)context)->tap(touchX, touchY);
}

static int contact(void* context, int contactStarted, int contactEnded, int touchX, int touchY) {
    auto* application = (SnakesApp*)context;
    if (application->view != SnakesApp::Play) {
        return 0;
    }
    application->contact(contactStarted, contactEnded, touchX, touchY);
    return 1;
}

static int draw(void* context, uint16_t** frameBuffer) {
    Renderer renderer;
    renderer.pixels = *frameBuffer;
    int result = ((SnakesApp*)context)->draw(renderer);
    *frameBuffer = renderer.pixels;
    return result;
}

static int exit_requested(void* context) {
    return ((SnakesApp*)context)->exitRequested;
}

static void diagnostics(void* context) {
    ((SnakesApp*)context)->diagnostics();
}

static void destroy(void* context) {
    auto* application = (SnakesApp*)context;
    application->close();
    application->~SnakesApp();
    host->release(application);
}

extern "C" __attribute__((visibility("default"))) int app_main(int argumentCount,
                                                               char** arguments) {
    if (argumentCount != 1 || !arguments) {
        return -1;
    }
    auto* launch = (FazLaunch*)arguments[0];
    if (launch->magic != FAZ_LAUNCH_MAGIC || launch->size < sizeof(*launch) ||
        launch->host->abi != FAZ_ABI_VERSION || launch->host->size < sizeof(FazHost)) {
        return -2;
    }
    host = launch->host;
    void* memory = host->allocate(sizeof(SnakesApp), 0);
    if (!memory) {
        return -3;
    }
    auto* application = new (memory) SnakesApp;
    *launch->app = {FAZ_ABI_VERSION, sizeof(FazApp), application,    begin,       tick,   key, tap,
                    contact,         draw,           exit_requested, diagnostics, destroy};
    return 0;
}
