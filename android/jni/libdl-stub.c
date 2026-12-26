// Minimal link-time stub for Android's /system/lib64/libdl.so (DT_NEEDED: libdl.so)
void* dlopen(const char* filename, int flags) { (void)filename; (void)flags; return 0; }
void* dlsym(void* handle, const char* symbol) { (void)handle; (void)symbol; return 0; }
int dlclose(void* handle) { (void)handle; return 0; }
char* dlerror(void) { return 0; }
