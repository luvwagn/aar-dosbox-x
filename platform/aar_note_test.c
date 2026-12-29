/*
 * AAR note for the module test apps (A32/A64 images; nothing on the host).
 * Display and input are optional, so every test loads; tests check what
 * they get.
 */
#include <aar/app.h>
#include <aar/note.h>

AAR_NOTE(0, 0, 0, AAR_GROUP_DISPLAY | AAR_GROUP_INPUT | AAR_GROUP_AUDIO | AAR_GROUP_CODEGEN)
