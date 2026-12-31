#ifndef ZF_TEST_BACKEND_H
#define ZF_TEST_BACKEND_H
#include <assert.h>
#include <stdint.h>
#include <string.h>

#define ZF_TEST_POOL_SLOTS 2u
#define ZF_TEST_POOL_BYTES 65664u
#define ZF_TEST_OP_MAX 64u

struct ZfTestOp { uint32_t op; uintptr_t p; uint32_t n; };

uint8_t zf_test_pool[ZF_TEST_POOL_SLOTS][ZF_TEST_POOL_BYTES] __attribute__((aligned(64)));
unsigned zf_owned, zf_mode, zf_active_flag = 1u, zf_ops_count;
struct ZfTestOp zf_ops[ZF_TEST_OP_MAX];

/* zf_mode: 0 normal, 1 pool_get -> NULL, 2 inactive, 3 profile mismatch,
 * 4 pool_get returns a buffer outside the dedicated pool, 5 mismatch with limit 0. */
static int zf_profile(FxZfRead read, uint32_t *limit) {
    (void)read;
    if (zf_mode == 3u) return 0;
    if (zf_mode == 5u) { *limit = 0u; return 0; }
    *limit = 511u;
    return 1;
}
static int zf_active(void) { return zf_mode != 2u && zf_active_flag != 0u; }
static uint8_t *zf_pool_get(uint32_t n) {
    assert(n == ZF_TEST_POOL_BYTES);
    if (zf_mode == 1u) return 0;
    if (zf_mode == 4u) { static uint8_t outside[ZF_TEST_POOL_BYTES] __attribute__((aligned(64))); return outside; }
    for (unsigned i = 0u; i < ZF_TEST_POOL_SLOTS; ++i)
        if (!(zf_owned & (1u << i))) { zf_owned |= 1u << i; return zf_test_pool[i]; }
    return 0;
}
static void zf_pool_put(uint8_t *raw) {
    for (unsigned i = 0u; i < ZF_TEST_POOL_SLOTS; ++i)
        if (raw == zf_test_pool[i]) { assert(zf_owned & (1u << i)); zf_owned &= ~(1u << i); return; }
    assert(0);
}
static int zf_pool_range(uintptr_t p) {
    return p == (uintptr_t)zf_test_pool[0] || p == (uintptr_t)zf_test_pool[1];
}
static void zf_cache(uintptr_t op, uint8_t *p, uint32_t n) {
    assert(zf_owned != 0u && n != 0u && (n % 64u) == 0u && ((uintptr_t)p % 64u) == 0u);
    assert(zf_ops_count < ZF_TEST_OP_MAX);
    zf_ops[zf_ops_count].op = (uint32_t)op;
    zf_ops[zf_ops_count].p = (uintptr_t)p;
    zf_ops[zf_ops_count].n = n;
    ++zf_ops_count;
}
#endif
