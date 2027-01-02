#ifndef FXI_ZF_DMA_CLEAN_H
#define FXI_ZF_DMA_CLEAN_H

#include <stdint.h>

/* Write-side DMA D-cache clean to PoC (DRAM) before Nikon SD/card DMA reads
 * CPU-written heap or stack buffers. Uses inline `dc cvac` + `dsb sy` on
 * freestanding AArch64 so no ROM call or Core v4 ABI export change is needed. */
static inline void fxi_zf_dma_clean_buf(const void *buf, uint32_t len) {
#if defined(__aarch64__)
    if (!buf || !len) return;
    uintptr_t start = (uintptr_t)buf & ~(uintptr_t)63u;
    uintptr_t end = (uintptr_t)buf + (uintptr_t)len;
    if (end < (uintptr_t)buf) return;
    __asm__ volatile("dsb sy" ::: "memory");
    for (uintptr_t p = start; p < end; p += 64u)
        __asm__ volatile("dc cvac, %0" :: "r"(p) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
#else
    (void)buf;
    (void)len;
#endif
}

#endif /* FXI_ZF_DMA_CLEAN_H */
