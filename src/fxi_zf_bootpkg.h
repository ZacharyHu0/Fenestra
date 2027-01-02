#ifndef FXI_ZF_BOOTPKG_H
#define FXI_ZF_BOOTPKG_H

#include <stdint.h>
#include <stddef.h>
#include "fenestra_memory.h"

/* Optional single-file boot preload container (FXZFBP01).
 * Layout:
 *   [0 .. 128)                     FxiZfBootPkgHeader (128 B)
 *   [128 .. 128 + count*128)       FxiZfBootPkgEntry[count] (128 B each)
 *   [128 + count*128 .. data_off)  Zero padding (data_off is 512 B aligned)
 *   [data_off .. total_bytes)      64 B aligned entry payloads (512 B total)
 *
 * dir_crc32 covers [0..24) + [32..data_off) (CRC fields [24..32) excluded).
 * body_crc32 covers [data_off..total_bytes).
 *
 * Strictly in fxi_* internal namespace so Core v4 ABI exports stay unchanged. */
#define FXI_ZF_BOOTPKG_MAGIC        "FXZFBP01"
#define FXI_ZF_BOOTPKG_VERSION      1u
#define FXI_ZF_BOOTPKG_MAX_ENTRIES  64u
#define FXI_ZF_BOOTPKG_MAX_BYTES    (4u * 1024u * 1024u)
#define FXI_ZF_BOOTPKG_KIND_WLM     1u
#define FXI_ZF_BOOTPKG_KIND_LOADORD 2u
#define FXI_ZF_BOOTPKG_FLAG_EARLY   1u

typedef struct {
    char     magic[8];          /* "FXZFBP01" */
    uint32_t version;           /* 1 */
    uint32_t header_bytes;      /* 128 */
    uint32_t entry_bytes;       /* 128 */
    uint32_t entry_count;       /* <= 64 */
    uint32_t dir_crc32;         /* CRC-32 of [0..24) + [32..data_offset) */
    uint32_t body_crc32;        /* CRC-32 of [data_offset..total_bytes) */
    uint32_t data_offset;       /* 512-byte aligned offset to payload body */
    uint32_t total_bytes;       /* 512-byte aligned total file size */
    uint32_t flags;             /* 0 */
    uint32_t reserved0;         /* 0 */
    uint8_t  target_sha256[32]; /* target application_sha256 */
    uint8_t  reserved1[48];     /* zero */
} FxiZfBootPkgHeader;

typedef struct {
    char     name[48];          /* ASCII filename, NUL-terminated */
    uint32_t kind;              /* FXI_ZF_BOOTPKG_KIND_* */
    uint32_t offset;            /* offset relative to file start (>= data_offset, 64B aligned) */
    uint32_t bytes;             /* exact payload size in bytes */
    uint32_t crc32;             /* IEEE CRC-32 of payload[0..bytes) */
    uint32_t image_bytes;       /* optional .wlm image_bytes (0 for loadord) */
    uint32_t entry_abi;         /* optional .wlm entry_abi */
    uint32_t required;          /* optional .wlm required caps */
    uint32_t flags;             /* optional FXI_ZF_BOOTPKG_FLAG_* */
    uint64_t optional;          /* optional .wlm optional caps */
    uint32_t period_ms;         /* optional */
    uint32_t budget_ms;         /* optional */
    uint32_t tier;              /* optional */
    uint32_t trigger_mask;      /* optional */
    uint8_t  reserved[24];      /* zero */
} FxiZfBootPkgEntry;

_Static_assert(sizeof(FxiZfBootPkgHeader) == 128u, "FxiZfBootPkgHeader must be 128B");
_Static_assert(sizeof(FxiZfBootPkgEntry) == 128u, "FxiZfBootPkgEntry must be 128B");

#if defined(__aarch64__) && defined(__clang__) &&     (!defined(__BYTE_ORDER__) || __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) &&     __has_builtin(__builtin_arm_rsr64)
#define FXI_ZF_BP_HW_CRC32 1
typedef uint64_t FxiZfBpCrcWord64 __attribute__((__may_alias__));
__attribute__((target("crc"), noinline))
static inline uint32_t fxi_zf_hw_crc32_step(uint32_t crc, const uint8_t *p, uint32_t bytes) {
    while (bytes && ((uintptr_t)p & 7u)) { crc = __builtin_arm_crc32b(crc, *p++); --bytes; }
    for (; bytes >= 8u; p += 8u, bytes -= 8u)
        crc = __builtin_arm_crc32d(crc, *(const FxiZfBpCrcWord64 *)(const void *)p);
    while (bytes--) crc = __builtin_arm_crc32b(crc, *p++);
    return crc;
}
#endif

static inline uint32_t fxi_zf_crc32_step(uint32_t crc, const void *data, uint32_t bytes) {
    if (!bytes) return crc;
    const uint8_t *p = (const uint8_t *)data;
#ifdef FXI_ZF_BP_HW_CRC32
    if ((__builtin_arm_rsr64("id_aa64isar0_el1") >> 16u) & 15u)
        return fxi_zf_hw_crc32_step(crc, p, bytes);
#endif
    static const uint32_t tbl[16] = {
        UINT32_C(0x00000000), UINT32_C(0x1db71064), UINT32_C(0x3b6e20c8), UINT32_C(0x26d930ac),
        UINT32_C(0x76dc4190), UINT32_C(0x6b6b51f4), UINT32_C(0x4db26158), UINT32_C(0x5005713c),
        UINT32_C(0xedb88320), UINT32_C(0xf00f9344), UINT32_C(0xd6d6a3e8), UINT32_C(0xcb61b38c),
        UINT32_C(0x9b64c2b0), UINT32_C(0x86d3d2d4), UINT32_C(0xa00ae278), UINT32_C(0xbdbdf21c)
    };
    for (uint32_t i = 0u; i < bytes; ++i) {
        crc ^= p[i];
        crc = (crc >> 4u) ^ tbl[crc & 15u];
        crc = (crc >> 4u) ^ tbl[crc & 15u];
    }
    return crc;
}

static inline uint32_t fxi_zf_hw_crc32(const void *data, uint32_t bytes) {
    if (!data && bytes) return 0u;
    return ~fxi_zf_crc32_step(UINT32_C(0xffffffff), data, bytes);
}

static inline int fxi_zf_bp_ieq(const char *a, const char *b) {
    if (!a || !b) return 0;
    for (uint32_t i = 0u; i < 48u; ++i) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return 0;
        if (!ca) return 1;
    }
    return 1;
}

static inline int fxi_zf_bootpkg_validate(const uint8_t *buf, uint32_t bytes,
                                          const uint8_t target_sha[32],
                                          const FxiZfBootPkgHeader **hdr_out,
                                          const FxiZfBootPkgEntry **ents_out) {
    if (!buf || !target_sha || bytes < 512u || (bytes & 511u) || bytes > FXI_ZF_BOOTPKG_MAX_BYTES)
        return 0;
    FxiZfBootPkgHeader h;
    memcpy(&h, buf, sizeof(h));
    if (memcmp(h.magic, FXI_ZF_BOOTPKG_MAGIC, 8u) != 0) return 0;
    if (h.version != FXI_ZF_BOOTPKG_VERSION ||
        h.header_bytes != sizeof(FxiZfBootPkgHeader) ||
        h.entry_bytes != sizeof(FxiZfBootPkgEntry) ||
        h.entry_count == 0u || h.entry_count > FXI_ZF_BOOTPKG_MAX_ENTRIES)
        return 0;
    if (h.total_bytes != bytes || (h.data_offset & 511u) != 0u ||
        h.data_offset < (uint32_t)(sizeof(FxiZfBootPkgHeader) + h.entry_count * sizeof(FxiZfBootPkgEntry)) ||
        h.data_offset > h.total_bytes)
        return 0;
    if (memcmp(h.target_sha256, target_sha, 32u) != 0) return 0;
    uint32_t dcrc = fxi_zf_crc32_step(UINT32_C(0xffffffff), buf, 24u);
    dcrc = ~fxi_zf_crc32_step(dcrc, buf + 32u, h.data_offset - 32u);
    if (dcrc != h.dir_crc32) return 0;
    uint32_t bcrc = fxi_zf_hw_crc32(buf + h.data_offset, h.total_bytes - h.data_offset);
    if (bcrc != h.body_crc32) return 0;
    const FxiZfBootPkgEntry *ents = (const FxiZfBootPkgEntry *)(const void *)(buf + sizeof(FxiZfBootPkgHeader));
    for (uint32_t i = 0u; i < h.entry_count; ++i) {
        const FxiZfBootPkgEntry *e = &ents[i];
        if (!e->name[0] || e->name[47] != '\0') return 0;
        if (e->kind != FXI_ZF_BOOTPKG_KIND_WLM && e->kind != FXI_ZF_BOOTPKG_KIND_LOADORD) return 0;
        if ((e->offset & 63u) != 0u || e->offset < h.data_offset ||
            e->bytes == 0u || e->offset > h.total_bytes || e->bytes > h.total_bytes - e->offset)
            return 0;
    }
    if (hdr_out) *hdr_out = (const FxiZfBootPkgHeader *)(const void *)buf;
    if (ents_out) *ents_out = ents;
    return 1;
}

static inline const FxiZfBootPkgEntry *fxi_zf_bootpkg_find(const uint8_t *buf, const char *name, uint32_t kind) {
    if (!buf || !name) return 0;
    const FxiZfBootPkgHeader *h = (const FxiZfBootPkgHeader *)(const void *)buf;
    const FxiZfBootPkgEntry *ents = (const FxiZfBootPkgEntry *)(const void *)(buf + sizeof(FxiZfBootPkgHeader));
    for (uint32_t i = 0u; i < h->entry_count; ++i) {
        if (ents[i].kind == kind && fxi_zf_bp_ieq(ents[i].name, name))
            return &ents[i];
    }
    return 0;
}

#endif /* FXI_ZF_BOOTPKG_H */
