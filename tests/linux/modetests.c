/* modetests: vm86test.c and ldttest.c in one program (one copy of the C
 * library on the BBTEST floppy). "modetests vm86" or "modetests ldt16". */
#include <stdio.h>
#include <string.h>

int vm86_main(void);
int ldt16_main(void);

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "vm86") == 0) return vm86_main();
    if (argc > 1 && strcmp(argv[1], "ldt16") == 0) return ldt16_main();
    printf("modetests vm86 | ldt16\n");
    return 1;
}
