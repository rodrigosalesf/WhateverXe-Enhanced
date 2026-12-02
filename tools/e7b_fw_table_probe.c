/* Project-owned userspace-only oracle for the upstream assembler table. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct fw_entry {
    const char *name;
    const unsigned char *bytes;
    uintptr_t size;
};
extern const struct fw_entry xg_fw_embedded[];
enum { FW_SIZE = 347904 };
_Static_assert(sizeof(struct fw_entry) == 24, "x86_64 table ABI");

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const struct fw_entry *e = xg_fw_embedded;
    if (!e[0].name || !e[0].bytes || e[0].size != FW_SIZE ||
        strcmp(e[0].name, "adlp_guc_70.bin") ||
        ((uintptr_t)e[0].bytes & 15u) ||
        e[1].name || e[1].bytes || e[1].size) {
        fputs("TABLE_REFUSED\n", stderr);
        return 1;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    unsigned char *expected = malloc(FW_SIZE);
    if (!expected) { fclose(f); return 2; }
    size_t n = fread(expected, 1, FW_SIZE, f);
    int extra = fgetc(f);
    int error = ferror(f);
    fclose(f);
    int ok = n == FW_SIZE && extra == EOF && !error &&
             memcmp(expected, e[0].bytes, FW_SIZE) == 0;
    free(expected);
    if (!ok) { fputs("FIRMWARE_BYTES_REFUSED\n", stderr); return 1; }
    printf("ADLP_TABLE_BYTES_PASS %d/%d; sentinel and alignment verified\n",
           FW_SIZE, FW_SIZE);
    return 0;
}
