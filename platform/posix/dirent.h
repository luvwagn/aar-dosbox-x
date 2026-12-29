/*
 * <dirent.h> for AAR (Amiga builds only).
 *
 * The bare-metal newlib that AAR apps link has no directory functions. These
 * sit on AAR's directory listing calls (aar_file_list_*), which the Amiga
 * client serves from AmigaDOS. Paths are AmigaDOS paths, as for every AAR
 * file call. Entries "." and ".." are not listed, as AmigaDOS has none.
 */
#ifndef DOSBOX_X_AAR_DIRENT_H
#define DOSBOX_X_AAR_DIRENT_H

#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DT_UNKNOWN 0
#define DT_DIR 4
#define DT_REG 8

struct dirent {
    ino_t d_ino;
    unsigned char d_type;      /* DT_DIR or DT_REG */
    char d_name[256];
};

typedef struct aarpc_dir DIR;

DIR *opendir(const char *path);
struct dirent *readdir(DIR *dir);
int closedir(DIR *dir);
void rewinddir(DIR *dir);
long telldir(DIR *dir);
void seekdir(DIR *dir, long pos);

#ifdef __cplusplus
}
#endif

#endif
