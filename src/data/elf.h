#ifndef NUWORLD_DATA_ELF_H
#define NUWORLD_DATA_ELF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Zeros outside the PT_LOAD file bytes (.sbss, .bss); NULL on success, else what is wrong with the file. */
const char *nw_elf_flatten(const void *file, size_t size, uint32_t base, uint32_t end, void *dst);

/* Reads len bytes strictly inside a PT_LOAD segment's file bytes; false if out of range or invalid ELF. */
bool nw_elf_read_bytes(const void *file, size_t size, uint32_t vaddr, void *dst, size_t len);
bool nw_elf_read_u32(const void *file, size_t size, uint32_t vaddr, uint32_t *out);
/* Copies a NUL-terminated string strictly inside a PT_LOAD segment's file bytes; ascii_only enforces 0x20..0x7E. */
bool nw_elf_read_cstr(const void *file, size_t size, uint32_t vaddr, char *out, size_t out_size, bool ascii_only);

#endif
