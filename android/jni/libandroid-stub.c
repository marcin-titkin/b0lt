// Link-time stub for Android system libandroid.so (ANativeWindow NDK ABI).
// Never packaged into APK; at runtime Android linker resolves to /system/lib64/libandroid.so.
#include <stdint.h>

typedef struct ANativeWindow ANativeWindow;
typedef struct ANativeWindow_Buffer ANativeWindow_Buffer;
typedef struct ARect ARect;

ANativeWindow* ANativeWindow_fromSurface(void* env, void* surface) { (void)env; (void)surface; return 0; }
void ANativeWindow_release(ANativeWindow* window) { (void)window; }
int32_t ANativeWindow_setBuffersGeometry(ANativeWindow* window, int32_t width, int32_t height, int32_t format) {
  (void)window; (void)width; (void)height; (void)format; return 0;
}
int32_t ANativeWindow_lock(ANativeWindow* window, ANativeWindow_Buffer* outBuffer, ARect* inOutDirtyBounds) {
  (void)window; (void)outBuffer; (void)inOutDirtyBounds; return 0;
}
int32_t ANativeWindow_unlockAndPost(ANativeWindow* window) { (void)window; return 0; }
