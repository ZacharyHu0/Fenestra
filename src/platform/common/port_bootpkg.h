#ifndef FENESTRA_PORT_BOOTPKG_H
#define FENESTRA_PORT_BOOTPKG_H

#include "port_state.h"

__attribute__((weak)) int fxi_port_dir_snapshot_bootpkg(const FxPortState *s, uint32_t *bytes_out, int *has_loadord_out);
__attribute__((weak)) int fxi_mem_same_name(const char *a, const char *b);
__attribute__((weak)) const FxModuleDirectory *fxi_bootpkg_try_attach(
    const FxPortState *s, const uint8_t target_sha[32], const FxModuleDirectory *use_io,
    void *ctx_storage, uint32_t ctx_bytes, FxModuleDirectory *out_io,
    uint8_t **alloc_out, const uint8_t **data_out);
__attribute__((weak)) void fxi_bootpkg_free(uint8_t *alloc);
__attribute__((weak)) int fxi_bootpkg_all_present(const uint8_t *pkg_data, const FxDiscoveredModule *entries, uint32_t count);
__attribute__((weak)) const uint8_t *fxi_bootpkg_slice(const uint8_t *pkg_data, const char *file, uint32_t expected_bytes);
__attribute__((weak)) uint8_t *fxi_bootpkg_clone_worker_buf(const uint8_t *pkg_ptr, uint32_t pkg_len, uint32_t *cap_out);
__attribute__((weak)) void fxi_bootpkg_cleanup_abort(FxPortState *s, FxModuleInventory *inv, uint8_t *pkg_alloc);
__attribute__((weak)) void fxi_bootpkg_init_cache(FxPortState *s, FxLoadTiming *lt, const FxModuleInventory *inv,
    const uint8_t *pkg_data, const uint8_t target_sha[32], uint8_t *all_bp_out, uint8_t *plan_cache_out,
    FxIndexCacheEntry **cached_out, uint32_t *cached_cnt_out);

#endif /* FENESTRA_PORT_BOOTPKG_H */
