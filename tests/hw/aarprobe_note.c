/* AARPROBE's note: 32 MiB of heap; display, input and code regions when the
 * platform has them (the probe skips what is missing). */
#include <aar/note.h>

AAR_NOTE(0, 32, 0, AAR_GROUP_DISPLAY | AAR_GROUP_INPUT | AAR_GROUP_CODEGEN)
