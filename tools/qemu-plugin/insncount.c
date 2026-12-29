/* insncount: a QEMU TCG plugin that counts the guest instructions a program
 * executes, exactly, and where.
 *
 *   qemu-arm -plugin libinsncount.so,out=<file> ...
 *
 * At exit it writes to <file> (default insncount.txt):
 *   total <instructions>
 *   tb <address of a translated block> <instructions executed in it>
 * for every block, most executed first, and after each of the busiest 400
 * (code=<n> changes that) a line "code <address> <instruction words>". Blocks at the same address (code
 * that was translated again) are added together. Unlike a timing run, the
 * numbers are the same on every run of the same program, so two builds of
 * the recompiler can be compared to a fraction of a percent, and
 * tools/insn_report.py turns the block list into a profile by function.
 *
 * Build: see tools/qemu-plugin/build.sh (needs qemu-plugin.h from the QEMU
 * source and a qemu-arm built with --enable-plugins).
 */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <qemu-plugin.h>

QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;

#define MAX_WORDS 48

struct block {
    uint64_t pc;
    uint64_t insns;         /* added to by the translated code itself */
    struct block *next;
    uint32_t n, words[MAX_WORDS];   /* the block's instructions (4-byte ones) */
};

static struct block *blocks;
static uint64_t total;
static const char *out_path = "insncount.txt";
static size_t code_blocks = 400;

static void tb_trans(qemu_plugin_id_t id, struct qemu_plugin_tb *tb)
{
    struct block *b = calloc(1, sizeof *b);
    const size_t n = qemu_plugin_tb_n_insns(tb);

    (void)id;
    if (!b)
        return;
    b->pc = qemu_plugin_tb_vaddr(tb);
    for (b->n = 0; b->n < n && b->n < MAX_WORDS; b->n++) {
        struct qemu_plugin_insn *insn = qemu_plugin_tb_get_insn(tb, b->n);
        if (qemu_plugin_insn_size(insn) != 4)
            break;
        memcpy(&b->words[b->n], qemu_plugin_insn_data(insn), 4);
    }
    b->next = blocks;
    blocks = b;
    qemu_plugin_register_vcpu_tb_exec_inline(tb, QEMU_PLUGIN_INLINE_ADD_U64, &b->insns, n);
    qemu_plugin_register_vcpu_tb_exec_inline(tb, QEMU_PLUGIN_INLINE_ADD_U64, &total, n);
}

static int by_pc(const void *a, const void *b)
{
    const struct block *x = *(struct block *const *)a, *y = *(struct block *const *)b;
    return x->pc < y->pc ? -1 : x->pc > y->pc;
}

static int by_insns(const void *a, const void *b)
{
    const struct block *x = *(struct block *const *)a, *y = *(struct block *const *)b;
    return x->insns > y->insns ? -1 : x->insns < y->insns;
}

static void at_exit(qemu_plugin_id_t id, void *p)
{
    struct block *b, **v;
    size_t n = 0, i, m = 0;
    FILE *f;

    (void)id;
    (void)p;
    for (b = blocks; b; b = b->next)
        n++;
    v = malloc((n + 1) * sizeof *v);
    f = fopen(out_path, "w");
    if (!v || !f)
        return;
    for (b = blocks, i = 0; b; b = b->next)
        v[i++] = b;
    qsort(v, n, sizeof *v, by_pc);
    for (i = 0; i < n; i++) {           /* merge blocks at the same address */
        if (m && v[m - 1]->pc == v[i]->pc)
            v[m - 1]->insns += v[i]->insns;
        else
            v[m++] = v[i];
    }
    qsort(v, m, sizeof *v, by_insns);
    fprintf(f, "total %" PRIu64 "\n", total);
    for (i = 0; i < m && v[i]->insns; i++) {
        fprintf(f, "tb %#" PRIx64 " %" PRIu64 "\n", v[i]->pc, v[i]->insns);
        if (i < code_blocks) {      /* the busiest blocks with their code */
            uint32_t j;
            fprintf(f, "code %#" PRIx64, v[i]->pc);
            for (j = 0; j < v[i]->n; j++)
                fprintf(f, " %08x", (unsigned)v[i]->words[j]);
            fprintf(f, "\n");
        }
    }
    fclose(f);
}

QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id, const qemu_info_t *info,
                                           int argc, char **argv)
{
    int i;

    (void)info;
    for (i = 0; i < argc; i++)
        if (!strncmp(argv[i], "out=", 4))
            out_path = strdup(argv[i] + 4);
        else if (!strncmp(argv[i], "code=", 5))
            code_blocks = (size_t)strtoul(argv[i] + 5, NULL, 0);
    qemu_plugin_register_vcpu_tb_trans_cb(id, tb_trans);
    qemu_plugin_register_atexit_cb(id, at_exit, NULL);
    return 0;
}
