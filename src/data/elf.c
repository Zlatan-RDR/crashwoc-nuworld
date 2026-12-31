#include "data/elf.h"

#include <string.h>

#define NW_ELF_EM_MIPS 8
#define NW_ELF_PT_LOAD 1

static uint16_t nw_elf_le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static uint32_t nw_elf_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

const char *nw_elf_flatten(const void *file, size_t size, uint32_t base, uint32_t end, void *dst)
{
    const uint8_t *b = file;
    if (size < 52 || memcmp(b, "\x7f" "ELF", 4) != 0) {
        return "not an ELF file";
    }
    if (b[4] != 1 || b[5] != 1 || nw_elf_le16(b + 18) != NW_ELF_EM_MIPS) {
        return "not a 32-bit little-endian MIPS ELF";
    }
    uint32_t phoff = nw_elf_le32(b + 28);
    uint16_t phentsize = nw_elf_le16(b + 42), phnum = nw_elf_le16(b + 44);
    if (phentsize < 32 || phoff > size || phnum > (size - phoff) / phentsize) {
        return "program headers out of range";
    }
    memset(dst, 0, end - base);
    for (uint16_t i = 0; i < phnum; i++) {
        const uint8_t *p = b + phoff + (size_t)i * phentsize;
        if (nw_elf_le32(p) != NW_ELF_PT_LOAD) {
            continue;
        }
        uint32_t offset = nw_elf_le32(p + 4), vaddr = nw_elf_le32(p + 8);
        uint32_t filesz = nw_elf_le32(p + 16), memsz = nw_elf_le32(p + 20);
        if (offset > size || filesz > size - offset || filesz > memsz || vaddr > UINT32_MAX - memsz) {
            return "segment out of range";
        }
        uint32_t lo = vaddr > base ? vaddr : base, hi = vaddr + filesz < end ? vaddr + filesz : end;
        if (lo < hi) {
            memcpy((uint8_t *)dst + (lo - base), b + offset + (lo - vaddr), hi - lo);
        }
    }
    return NULL;
}

static bool nw_elf_phdrs(const uint8_t *b, size_t size, uint32_t *phoff, uint16_t *phentsize, uint16_t *phnum)
{
    if (size < 52 || memcmp(b, "\x7f" "ELF", 4) != 0) {
        return false;
    }
    if (b[4] != 1 || b[5] != 1 || nw_elf_le16(b + 18) != NW_ELF_EM_MIPS) {
        return false;
    }
    *phoff = nw_elf_le32(b + 28);
    *phentsize = nw_elf_le16(b + 42);
    *phnum = nw_elf_le16(b + 44);
    return *phentsize >= 32 && *phoff <= size && *phnum <= (size - *phoff) / *phentsize;
}

static const uint8_t *nw_elf_pt_load_ptr(const void *file, size_t size, uint32_t addr, size_t *avail)
{
    const uint8_t *b = file;
    uint32_t phoff;
    uint16_t phentsize, phnum;
    if (!nw_elf_phdrs(b, size, &phoff, &phentsize, &phnum)) {
        return NULL;
    }
    for (uint16_t i = 0; i < phnum; i++) {
        const uint8_t *p = b + phoff + (size_t)i * phentsize;
        if (nw_elf_le32(p) != NW_ELF_PT_LOAD) {
            continue;
        }
        uint32_t offset = nw_elf_le32(p + 4), vaddr = nw_elf_le32(p + 8);
        uint32_t filesz = nw_elf_le32(p + 16), memsz = nw_elf_le32(p + 20);
        if (offset > size || filesz > size - offset || filesz > memsz || vaddr > UINT32_MAX - memsz) {
            return NULL;
        }
        if (addr >= vaddr && addr - vaddr < filesz) {
            *avail = filesz - (addr - vaddr);
            return b + offset + (addr - vaddr);
        }
    }
    return NULL;
}

bool nw_elf_read_bytes(const void *file, size_t size, uint32_t vaddr, void *dst, size_t len)
{
    size_t avail = 0;
    const uint8_t *p = nw_elf_pt_load_ptr(file, size, vaddr, &avail);
    if (!p || len > avail) {
        return false;
    }
    memcpy(dst, p, len);
    return true;
}

bool nw_elf_read_u32(const void *file, size_t size, uint32_t vaddr, uint32_t *out)
{
    uint8_t buf[4];
    if (!nw_elf_read_bytes(file, size, vaddr, buf, sizeof(buf))) {
        return false;
    }
    *out = nw_elf_le32(buf);
    return true;
}

bool nw_elf_read_cstr(const void *file, size_t size, uint32_t vaddr, char *out, size_t out_size, bool ascii_only)
{
    size_t avail = 0;
    const uint8_t *p = nw_elf_pt_load_ptr(file, size, vaddr, &avail);
    if (!p || out_size == 0) {
        return false;
    }
    size_t limit = avail < out_size ? avail : out_size;
    for (size_t i = 0; i < limit; i++) {
        uint8_t c = p[i];
        if (c == 0) {
            if (ascii_only && i == 0) {
                return false;
            }
            if (out) {
                memcpy(out, p, i);
                out[i] = '\0';
            }
            return true;
        }
        if (ascii_only && (c < 0x20 || c > 0x7E)) {
            return false;
        }
    }
    return false;
}
