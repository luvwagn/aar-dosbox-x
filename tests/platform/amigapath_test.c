/*
 * Module test: POSIX-style paths to AmigaDOS paths (platform/posix/amigapath.c).
 */
#include <aar/app.h>
#include <stdio.h>
#include <string.h>

#include "../check.h"
#include "../../platform/posix/amigapath.h"

static int failures;

static void expect(const char *in, const char *want)
{
    char out[256];
    int rc = aarpc_amiga_path(in, out, sizeof out);
    if (rc != 0 || strcmp(out, want) != 0) {
        printf("FAIL: \"%s\" -> \"%s\" (rc %d), want \"%s\"\n", in, rc == 0 ? out : "", rc, want);
        failures++;
    }
}

int aar_main(int argc, char **argv)
{
    char small[8];
    (void)argc;
    (void)argv;

    expect("", "");
    expect(".", "");
    expect("./", "");
    expect("c", "c");
    expect("c/", "c");
    expect("./c/", "c");
    expect("c/./GAME.EXE", "c/GAME.EXE");
    expect("c//GAME.EXE", "c/GAME.EXE");
    expect("/name", "name");              /* getcwd() "" + "/" + name */
    expect("//a/b", "a/b");
    expect("a/b/../c", "a/c");
    expect("a/..", "");
    expect("a/b/../../c", "c");
    expect("..", "/");                     /* leaves the root: refused by AAR */
    expect("../x", "/x");
    expect("../../x", "//x");
    expect("DH1:Games", "DH1:Games");
    expect("DH1:Games/", "DH1:Games");
    expect("DH1:Games/./Doom/../Quake", "DH1:Games/Quake");
    expect("DH1:", "DH1:");
    expect("BLOCK:FD14FULL.IMG", "BLOCK:FD14FULL.IMG");
    expect("Work:a//b/.", "Work:a/b");

    CHECK(aarpc_amiga_path("abcdefghij", small, sizeof small) == -1, "an overlong path must not fit");
    CHECK(aarpc_amiga_path("a/b/c", small, sizeof small) == 0 && strcmp(small, "a/b/c") == 0, "a path that just fits");

    CHECK(failures == 0, "%d path(s) translated wrongly", failures);
    return CHECK_DONE("amigapath_test");
}
