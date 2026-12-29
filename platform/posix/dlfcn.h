/*
 * <dlfcn.h> for AAR (Amiga builds only). AAR images load no shared
 * libraries, so dlopen() always fails; callers (Glide pass-through) then
 * report the library as missing.
 */
#ifndef DOSBOX_X_AAR_DLFCN_H
#define DOSBOX_X_AAR_DLFCN_H

#define RTLD_LAZY   1
#define RTLD_NOW    2
#define RTLD_GLOBAL 0x100
#define RTLD_LOCAL  0

#ifdef __cplusplus
extern "C" {
#endif

static inline void *dlopen(const char *file, int mode) { (void)file; (void)mode; return 0; }
static inline void *dlsym(void *handle, const char *name) { (void)handle; (void)name; return 0; }
static inline int dlclose(void *handle) { (void)handle; return 0; }
static inline char *dlerror(void) { return (char *)"shared libraries are not supported on AAR"; }

#ifdef __cplusplus
}
#endif

#endif
