"""Offline tests for the Zf aligned-pool card I/O helpers (FX_ZF_STREAM_TEST backend)."""
from __future__ import annotations

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS_C = r'''
#include "fenestra_zf_stream.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SECTOR 512u
#define WINDOW 65536u
#define OP_GUARD 0x40d30e58u
#define OP_IVAC  0x40d30dd0u
#define OP_CVAC  0x40d30d48u

extern unsigned zf_owned, zf_mode, zf_active_flag, zf_ops_count;
struct ZfTestOp { uint32_t op; uintptr_t p; uint32_t n; };
extern struct ZfTestOp zf_ops[64];
extern uint8_t zf_test_pool[2][65664];

static uint8_t file_data[400000];
static uint32_t file_size, file_pos;
static uint8_t dst_buf[400000];
static unsigned calls, bulk_calls, small_calls, small_max, max_req, uncapped_calls;
static unsigned err_inject, over_by, guard_corrupt, short_first, flip_inactive;
static uintptr_t last_bulk_ptr;
static int allow_uncapped;

static void reset_io(void) {
    calls = bulk_calls = small_calls = small_max = max_req = uncapped_calls = 0u;
    err_inject = over_by = guard_corrupt = short_first = flip_inactive = 0u;
    allow_uncapped = 0;
    last_bulk_ptr = 0u;
    zf_ops_count = 0u;
}

static uint32_t fake_read(int32_t fd, void *dst, uint32_t n, uint32_t *got) {
    (void)fd;
    ++calls;
    if (allow_uncapped) {
        ++uncapped_calls;
        if (n > max_req) max_req = n;
        uint32_t avail = file_size > file_pos ? file_size - file_pos : 0u;
        uint32_t take = n < avail ? n : avail;
        if (take) memcpy(dst, file_data + file_pos, take);
        file_pos += take;
        *got = take;
        return 0u;
    }
    if (n > 511u) {
        assert((n % SECTOR) == 0u && n <= WINDOW && n != 0u);
        assert(((uintptr_t)dst % 64u) == 0u);
        assert(dst == zf_test_pool[0] + 64u || dst == zf_test_pool[1] + 64u);
        ++bulk_calls;
        last_bulk_ptr = (uintptr_t)dst;
    } else {
        ++small_calls;
        if (n > small_max) small_max = n;
    }
    if (n > max_req) max_req = n;
    if (err_inject) return err_inject;
    if (flip_inactive && n > 511u) zf_active_flag = 0u;
    uint32_t avail = file_size > file_pos ? file_size - file_pos : 0u;
    uint32_t take = n < avail ? n : avail;
    if (short_first && n > 511u) { take = short_first; short_first = 0u; }
    if (take) memcpy(dst, file_data + file_pos, take);
    if (n > 511u && guard_corrupt == 1u) ((uint8_t *)dst)[-1] = 0x00u;
    if (n > 511u && guard_corrupt == 2u) ((uint8_t *)dst)[n] = 0x00u;
    file_pos += take;
    *got = over_by ? n + over_by : take;
    return 0u;
}

static uint32_t fake_write(int32_t fd, const void *src, uint32_t n, uint32_t *done, void *arg) {
    (void)fd; (void)arg;
    ++calls;
    if (allow_uncapped) {
        ++uncapped_calls;
        if (n > max_req) max_req = n;
        if (file_pos + n > sizeof(file_data)) return 1u;
        if (n) memcpy(file_data + file_pos, src, n);
        file_pos += n;
        *done = n;
        return 0u;
    }
    if (n > 511u) {
        assert((n % SECTOR) == 0u && n <= WINDOW && n != 0u);
        assert(((uintptr_t)src % 64u) == 0u);
        assert(src == zf_test_pool[0] + 64u || src == zf_test_pool[1] + 64u);
        ++bulk_calls;
        last_bulk_ptr = (uintptr_t)src;
    } else {
        ++small_calls;
        if (n > small_max) small_max = n;
    }
    if (n > max_req) max_req = n;
    if (err_inject) return err_inject;
    uint32_t take = n;
    if (short_first && n > 511u) { take = short_first; short_first = 0u; }
    if (file_pos + take > sizeof(file_data)) return 1u;
    if (take) memcpy(file_data + file_pos, src, take);
    if (n > 511u && guard_corrupt == 1u) ((uint8_t *)src)[-1] = 0x00u;
    if (n > 511u && guard_corrupt == 2u) ((uint8_t *)src)[n] = 0x00u;
    file_pos += take;
    *done = over_by ? n + over_by : take;
    return 0u;
}

static void fill_pattern(uint8_t *b, uint32_t n, uint32_t seed) {
    for (uint32_t i = 0u; i < n; ++i) b[i] = (uint8_t)((i * 131u + seed * 17u) & 0xffu);
}

static void expect_read_ops(unsigned base, uintptr_t payload, uint32_t take) {
    assert(zf_ops_count - base == 4u);
    assert(zf_ops[base].op == OP_GUARD && zf_ops[base].p == payload - 64u && zf_ops[base].n == 64u);
    assert(zf_ops[base + 1u].op == OP_GUARD && zf_ops[base + 1u].p == payload + take && zf_ops[base + 1u].n == 64u);
    assert(zf_ops[base + 2u].op == OP_IVAC && zf_ops[base + 2u].p == payload && zf_ops[base + 2u].n == take);
    assert(zf_ops[base + 3u].op == OP_CVAC && zf_ops[base + 3u].p == payload && zf_ops[base + 3u].n == take);
}

static void expect_write_ops(unsigned base, uintptr_t payload, uint32_t take) {
    assert(zf_ops_count - base == 3u);
    assert(zf_ops[base].op == OP_GUARD && zf_ops[base].p == payload - 64u && zf_ops[base].n == 64u);
    assert(zf_ops[base + 1u].op == OP_GUARD && zf_ops[base + 1u].p == payload + take && zf_ops[base + 1u].n == 64u);
    assert(zf_ops[base + 2u].op == OP_CVAC && zf_ops[base + 2u].p == payload && zf_ops[base + 2u].n == take);
    for (unsigned i = base; i < zf_ops_count; ++i) assert(zf_ops[i].op != OP_IVAC);
}

static void test_read_chunks(FxZfIo *io) {
    reset_io(); zf_mode = 0u; zf_active_flag = 1u;
    file_size = 174120u; file_pos = 0u; fill_pattern(file_data, file_size, 1u);
    memset(dst_buf, 0, file_size);
    uint32_t pos = 0u;
    while (pos < file_size) {
        unsigned base = zf_ops_count, bc = bulk_calls;
        uint32_t got = 0u;
        uint32_t err = fxi_zf_io_read(io, 7, pos, dst_buf + pos, file_size - pos, &got);
        assert(err == 0u && got > 0u && got <= file_size - pos);
        if (bulk_calls != bc) {
            uint32_t take = (file_size - pos) & ~(SECTOR - 1u);
            if (take > WINDOW) take = WINDOW;
            expect_read_ops(base, last_bulk_ptr, take);
            assert(got == take);
        } else {
            assert(got <= 511u);
            assert(zf_ops_count == base);
        }
        pos += got;
    }
    assert(pos == file_size && memcmp(dst_buf, file_data, file_size) == 0);
    assert(bulk_calls == 3u && small_calls == 1u && small_max == 40u && max_req == WINDOW);
    assert(zf_owned == 0u);
}

static void test_read_eof_short(FxZfIo *io) {
    reset_io(); zf_mode = 0u; zf_active_flag = 1u;
    file_size = 216u; file_pos = 0u; fill_pattern(file_data, file_size, 2u);
    memset(dst_buf, 0, 200u);
    unsigned base = zf_ops_count;
    uint32_t got = 0u;
    uint32_t err = fxi_zf_io_read(io, 7, 0u, dst_buf, 9792u, &got);
    assert(err == 0u && got == 216u && memcmp(dst_buf, file_data, 216u) == 0);
    assert(bulk_calls == 1u && small_calls == 0u && max_req == 9728u);
    expect_read_ops(base, last_bulk_ptr, 9728u);
    err = fxi_zf_io_read(io, 7, got, dst_buf + got, 9792u - got, &got);
    assert(err == 0u && got == 0u && small_calls == 1u && small_max == 296u && zf_owned == 0u);
}

static void test_read_unaligned(FxZfIo *io) {
    reset_io(); zf_mode = 0u; zf_active_flag = 1u;
    file_size = 5000u; file_pos = 96u; fill_pattern(file_data, file_size, 3u);
    memset(dst_buf + 96, 0, 2000u);
    uint32_t pos = 96u, target = 2096u;
    while (pos < target) {
        unsigned base = zf_ops_count, bc = bulk_calls;
        uint32_t got = 0u;
        uint32_t err = fxi_zf_io_read(io, 7, pos, dst_buf + pos, target - pos, &got);
        assert(err == 0u && got > 0u && got <= target - pos);
        if (bulk_calls != bc) {
            uint32_t take = (target - pos) & ~(SECTOR - 1u);
            expect_read_ops(base, last_bulk_ptr, take);
            assert(got == take);
        } else {
            assert(got <= 511u && zf_ops_count == base);
        }
        pos += got;
    }
    assert(pos == target && memcmp(dst_buf + 96u, file_data + 96u, 2000u) == 0);
    assert(bulk_calls == 1u && small_calls == 2u && small_max == 416u && zf_owned == 0u);
}

static void test_read_faults(FxZfIo *io) {
    reset_io(); zf_mode = 0u; zf_active_flag = 1u;
    file_size = 4096u; file_pos = 0u; fill_pattern(file_data, file_size, 4u);
    uint32_t got = 0u;

    /* pool allocation returns NULL -> capped small fallback */
    reset_io(); zf_mode = 1u;
    uint32_t err = fxi_zf_io_read(io, 7, 0u, dst_buf, 4096u, &got);
    assert(err == 0u && got == 511u && small_calls == 1u && max_req == 511u && zf_ops_count == 0u && zf_owned == 0u);
    zf_mode = 0u;

    /* inactive -> capped small fallback */
    reset_io(); zf_active_flag = 0u; file_pos = 0u;
    err = fxi_zf_io_read(io, 7, 0u, dst_buf, 4096u, &got);
    assert(err == 0u && got == 511u && max_req == 511u && zf_ops_count == 0u);
    zf_active_flag = 1u;

    /* pool pointer outside dedicated range -> error, no free, no raw call */
    reset_io(); zf_mode = 4u;
    err = fxi_zf_io_read(io, 7, 0u, dst_buf, 1024u, &got);
    assert(err == 1u && got == 0u && calls == 0u && zf_owned == 0u);
    zf_mode = 0u;

    /* raw read error */
    reset_io(); err_inject = 7u; file_pos = 0u;
    err = fxi_zf_io_read(io, 7, 0u, dst_buf, 1024u, &got);
    assert(err == 7u && got == 0u && calls == 1u && bulk_calls == 1u && zf_owned == 0u);
    assert(zf_ops_count == 3u && zf_ops[2].op == OP_IVAC);

    /* over-returned length */
    reset_io(); over_by = 1u; file_pos = 0u;
    err = fxi_zf_io_read(io, 7, 0u, dst_buf, 1024u, &got);
    assert(err == 1u && got == 0u && zf_owned == 0u && zf_ops_count == 3u);

    /* guard corruption during read (both sides) */
    for (unsigned side = 1u; side <= 2u; ++side) {
        reset_io(); guard_corrupt = side; file_pos = 0u;
        memset(dst_buf, 0xA5, 1024u);
        err = fxi_zf_io_read(io, 7, 0u, dst_buf, 1024u, &got);
        assert(err == 1u && got == 0u && zf_owned == 0u && zf_ops_count == 4u);
        for (unsigned i = 0u; i < 1024u; ++i) assert(dst_buf[i] == 0xA5u);
    }

    /* device becomes inactive during the bulk read -> reject */
    reset_io(); flip_inactive = 1u; file_pos = 0u;
    err = fxi_zf_io_read(io, 7, 0u, dst_buf, 1024u, &got);
    assert(err == 1u && got == 0u && zf_owned == 0u && zf_ops_count == 4u);
    zf_active_flag = 1u;

    /* profile mismatch / other-target limit 0 fallbacks */
    FxZfIo io3;
    reset_io(); zf_mode = 3u;
    fxi_zf_io_begin(&io3, fake_read, fake_write, 511u);
    assert(io3.enabled == 0u && io3.write_ok == 0u);
    file_pos = 0u;
    err = fxi_zf_io_read(&io3, 7, 0u, dst_buf, 4096u, &got);
    assert(err == 0u && got == 511u && max_req == 511u && zf_ops_count == 0u);
    FxZfIo io5;
    reset_io(); zf_mode = 5u; allow_uncapped = 1;
    fxi_zf_io_begin(&io5, fake_read, fake_write, 0u);
    assert(io5.enabled == 0u && io5.limit == 0u);
    file_pos = 0u;
    err = fxi_zf_io_read(&io5, 7, 0u, dst_buf, 4096u, &got);
    assert(err == 0u && got == 4096u && uncapped_calls == 1u && max_req == 4096u && zf_ops_count == 0u);
    zf_mode = 0u;
}

static void test_write_chunks(FxZfIo *io) {
    reset_io(); zf_mode = 0u; zf_active_flag = 1u;
    fill_pattern(dst_buf, 174120u, 9u);
    file_size = 174120u; file_pos = 0u; memset(file_data, 0, file_size);
    uint32_t pos = 0u;
    while (pos < file_size) {
        unsigned base = zf_ops_count, bc = bulk_calls;
        uint32_t wrote = 0u;
        uint32_t err = fxi_zf_io_write(io, 7, pos, dst_buf + pos, file_size - pos, &wrote);
        assert(err == 0u && wrote > 0u && wrote <= file_size - pos);
        if (bulk_calls != bc) {
            uint32_t take = (file_size - pos) & ~(SECTOR - 1u);
            if (take > WINDOW) take = WINDOW;
            expect_write_ops(base, last_bulk_ptr, take);
            assert(wrote == take);
        } else {
            assert(wrote <= 511u && zf_ops_count == base);
        }
        pos += wrote;
    }
    assert(pos == file_size && memcmp(file_data, dst_buf, file_size) == 0);
    assert(bulk_calls == 3u && small_calls == 1u && small_max == 40u && max_req == WINDOW && zf_owned == 0u);
}

static void test_write_unaligned_and_short(FxZfIo *io) {
    reset_io(); zf_mode = 0u; zf_active_flag = 1u;
    fill_pattern(dst_buf, 1000u, 11u);
    file_size = 5000u; file_pos = 96u; memset(file_data, 0, file_size);
    uint32_t pos = 96u, target = 1096u;
    while (pos < target) {
        unsigned base = zf_ops_count, bc = bulk_calls;
        uint32_t wrote = 0u;
        uint32_t err = fxi_zf_io_write(io, 7, pos, dst_buf + (pos - 96u), target - pos, &wrote);
        assert(err == 0u && wrote > 0u && wrote <= target - pos);
        if (bulk_calls != bc) {
            uint32_t take = (target - pos) & ~(SECTOR - 1u);
            expect_write_ops(base, last_bulk_ptr, take);
            assert(wrote == take);
        } else {
            assert(wrote <= 511u && zf_ops_count == base);
        }
        pos += wrote;
    }
    assert(pos == target && memcmp(file_data + 96u, dst_buf, 1000u) == 0);
    assert(bulk_calls == 1u && small_calls == 2u && small_max == 416u && zf_owned == 0u);

    /* short bulk write returns partial done; caller loop completes */
    reset_io(); zf_mode = 0u; zf_active_flag = 1u;
    fill_pattern(dst_buf, 174120u, 12u);
    file_size = 174120u; file_pos = 0u; memset(file_data, 0, file_size);
    short_first = 4096u;
    pos = 0u;
    unsigned first = 1u;
    while (pos < file_size) {
        uint32_t wrote = 0u;
        uint32_t err = fxi_zf_io_write(io, 7, pos, dst_buf + pos, file_size - pos, &wrote);
        assert(err == 0u && wrote > 0u && wrote <= file_size - pos);
        if (first) { assert(wrote == 4096u); first = 0u; }
        pos += wrote;
    }
    assert(pos == file_size && memcmp(file_data, dst_buf, file_size) == 0 && zf_owned == 0u);
}

static void test_write_faults(FxZfIo *io) {
    fill_pattern(dst_buf, 4096u, 13u);
    uint32_t wrote = 0u;

    reset_io(); zf_mode = 0u; zf_active_flag = 1u; file_size = 4096u; file_pos = 0u;
    err_inject = 9u;
    uint32_t err = fxi_zf_io_write(io, 7, 0u, dst_buf, 1024u, &wrote);
    assert(err == 9u && wrote == 0u && calls == 1u && bulk_calls == 1u && zf_owned == 0u && zf_ops_count == 3u);

    reset_io(); over_by = 1u; file_pos = 0u;
    err = fxi_zf_io_write(io, 7, 0u, dst_buf, 1024u, &wrote);
    assert(err == 1u && wrote == 0u && zf_owned == 0u && zf_ops_count == 3u);

    for (unsigned side = 1u; side <= 2u; ++side) {
        reset_io(); guard_corrupt = side; file_pos = 0u;
        err = fxi_zf_io_write(io, 7, 0u, dst_buf, 1024u, &wrote);
        assert(err == 1u && wrote == 0u && zf_owned == 0u && zf_ops_count == 3u);
    }

    reset_io(); zf_mode = 1u; file_pos = 0u;
    err = fxi_zf_io_write(io, 7, 0u, dst_buf, 4096u, &wrote);
    assert(err == 0u && wrote == 511u && small_calls == 1u && max_req == 511u && zf_ops_count == 0u);
    zf_mode = 0u;

    reset_io(); zf_active_flag = 0u; file_pos = 0u;
    err = fxi_zf_io_write(io, 7, 0u, dst_buf, 4096u, &wrote);
    assert(err == 0u && wrote == 511u && max_req == 511u && zf_ops_count == 0u);
    zf_active_flag = 1u;

    FxZfIo io3; reset_io(); zf_mode = 3u; file_pos = 0u;
    fxi_zf_io_begin(&io3, fake_read, fake_write, 511u);
    err = fxi_zf_io_write(&io3, 7, 0u, dst_buf, 4096u, &wrote);
    assert(err == 0u && wrote == 511u && max_req == 511u && zf_ops_count == 0u);
    zf_mode = 0u;

    /* enabled read profile but write pointer not matched -> no bulk write */
    FxZfIo io0; reset_io(); zf_mode = 0u;
    fxi_zf_io_begin(&io0, fake_read, fake_write, 511u);
    io0.write_ok = 0u; file_pos = 0u;
    err = fxi_zf_io_write(&io0, 7, 0u, dst_buf, 2048u, &wrote);
    assert(err == 0u && wrote == 511u && max_req == 511u && zf_ops_count == 0u);

    /* null write pointer is rejected */
    FxZfIo io_null;
    reset_io(); fxi_zf_io_begin(&io_null, fake_read, 0, 511u);
    err = fxi_zf_io_write(&io_null, 7, 0u, dst_buf, 512u, &wrote);
    assert(err == 1u && wrote == 0u && calls == 0u && zf_owned == 0u);
}

int main(void) {
    FxZfIo io;
    zf_mode = 0u; zf_active_flag = 1u; zf_owned = 0u; zf_ops_count = 0u;
    fxi_zf_io_begin(&io, fake_read, fake_write, 511u);
    assert(io.enabled == 1u && io.write_ok == 1u && io.limit == 511u);
    test_read_chunks(&io);
    test_read_eof_short(&io);
    test_read_unaligned(&io);
    test_read_faults(&io);
    test_write_chunks(&io);
    test_write_unaligned_and_short(&io);
    test_write_faults(&io);
    assert(zf_owned == 0u && zf_ops_count <= 64u);
    puts("PASS zf aligned io read/write chunks, cache ops, guards, fallbacks");
    return 0;
}
'''

HARNESS_NVM_C = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "platform/common/port_nvm_guard_glue.c"

extern unsigned zf_owned, zf_mode, zf_active_flag, zf_ops_count;
struct ZfTestOp { uint32_t op; uintptr_t p; uint32_t n; };
extern struct ZfTestOp zf_ops[64];
extern uint8_t zf_test_pool[2][65664];

#define OP_GUARD 0x40d30e58u
#define OP_IVAC  0x40d30dd0u
#define OP_CVAC  0x40d30d48u

static uint8_t card[200000];
static uint32_t card_len;
static uint32_t fd_pos[16];
static unsigned open_count, close_count;
static unsigned raw_calls, raw_bulk, raw_small, raw_max, raw_err, raw_short_first;

static void fill(uint8_t *b, uint32_t n, uint32_t seed) {
    for (uint32_t i = 0u; i < n; ++i) b[i] = (uint8_t)((i * 73u + seed * 29u) & 0xffu);
}

static int32_t fake_open(const char *path, uint32_t flags, uint32_t attr) {
    (void)path; (void)flags; (void)attr;
    ++open_count;
    fd_pos[5] = 0u;
    return 5;
}
static uint32_t fake_close(int32_t fd) { (void)fd; ++close_count; return 0u; }

static uint32_t fake_read(int32_t fd, void *dst, uint32_t n, uint32_t *got) {
    ++raw_calls;
    if (n > 511u) {
        assert((n % 512u) == 0u && n <= 65536u && n != 0u);
        assert(((uintptr_t)dst % 64u) == 0u);
        assert(dst == zf_test_pool[0] + 64u || dst == zf_test_pool[1] + 64u);
        ++raw_bulk;
    } else {
        ++raw_small;
    }
    if (n > raw_max) raw_max = n;
    if (raw_err) return raw_err;
    uint32_t pos = fd < 16 ? fd_pos[fd] : 0u;
    uint32_t avail = card_len > pos ? card_len - pos : 0u;
    uint32_t take = n < avail ? n : avail;
    if (take) memcpy(dst, card + pos, take);
    if (fd < 16) fd_pos[fd] = pos + take;
    *got = take;
    return 0u;
}

static uint32_t fake_write(int32_t fd, const void *src, uint32_t n, uint32_t *done, void *arg) {
    (void)arg;
    ++raw_calls;
    if (n > 511u) {
        assert((n % 512u) == 0u && n <= 65536u && n != 0u);
        assert(((uintptr_t)src % 64u) == 0u);
        assert(src == zf_test_pool[0] + 64u || src == zf_test_pool[1] + 64u);
        ++raw_bulk;
    } else {
        ++raw_small;
    }
    if (n > raw_max) raw_max = n;
    if (raw_err) return raw_err;
    uint32_t pos = fd < 16 ? fd_pos[fd] : 0u;
    uint32_t take = n;
    if (raw_short_first && n > 511u) { take = 4096u; raw_short_first = 0u; }
    assert(pos + take <= sizeof(card));
    if (take) memcpy(card + pos, src, take);
    if (fd < 16) fd_pos[fd] = pos + take;
    if (pos + take > card_len) card_len = pos + take;
    *done = take;
    return 0u;
}

static FxPortNvmSpec sp;
static FxPortBoardProfile board;
static FxPortServicesV4 svc;

const FxPortServicesV4 *fx_core_services(void) { return &svc; }
FxNvmVirtualStore *fx_core_nvm_store(void) { return 0; }
const FxPortBoardProfile *fx_port_board(void) { return &board; }
int fx_nvm_guard_should_block(const FxNvmGuard *guard, uint32_t block_id) { (void)guard; (void)block_id; return 0; }
int fx_port_nvm_guard_active(void) { return 0; }

static void reset_counters(void) {
    open_count = close_count = raw_calls = raw_bulk = raw_small = raw_max = raw_err = raw_short_first = 0u;
    zf_ops_count = 0u;
}

static void check_all_read_ops(unsigned blocks) {
    assert(zf_ops_count == blocks * 4u);
    for (unsigned b = 0u; b < blocks; ++b) {
        unsigned i = b * 4u;
        assert(zf_ops[i].op == OP_GUARD && zf_ops[i].n == 64u);
        assert(zf_ops[i + 1u].op == OP_GUARD && zf_ops[i + 1u].n == 64u);
        assert(zf_ops[i + 2u].op == OP_IVAC && zf_ops[i + 2u].n > 511u);
        assert(zf_ops[i + 3u].op == OP_CVAC && zf_ops[i + 3u].p == zf_ops[i + 2u].p && zf_ops[i + 3u].n == zf_ops[i + 2u].n);
        assert(zf_ops[i].p == zf_ops[i + 2u].p - 64u);
        assert(zf_ops[i + 1u].p == zf_ops[i + 2u].p + zf_ops[i + 2u].n);
    }
}

static void check_write_ops(void) {
    assert(zf_ops_count >= 3u && (zf_ops_count % 3u) == 0u);
    for (unsigned b = 0u; b * 3u < zf_ops_count; ++b) {
        unsigned i = b * 3u;
        assert(zf_ops[i].op == OP_GUARD && zf_ops[i].n == 64u);
        assert(zf_ops[i + 1u].op == OP_GUARD && zf_ops[i + 1u].n == 64u);
        assert(zf_ops[i + 2u].op == OP_CVAC && zf_ops[i + 2u].n > 511u);
        assert(zf_ops[i].p == zf_ops[i + 2u].p - 64u);
        assert(zf_ops[i + 1u].p == zf_ops[i + 2u].p + zf_ops[i + 2u].n);
    }
    for (unsigned i = 0u; i < zf_ops_count; ++i) assert(zf_ops[i].op != OP_IVAC);
}

int main(void) {
    zf_mode = 0u; zf_active_flag = 1u; zf_owned = 0u;
    memset(&sp, 0, sizeof(sp)); memset(&board, 0, sizeof(board)); memset(&svc, 0, sizeof(svc));
    board.card_read_max = 511u;
    board.card_open = (uintptr_t)fake_open; board.card_close = (uintptr_t)fake_close;
    board.card_read = (uintptr_t)fake_read; board.card_write = (uintptr_t)fake_write;
    sp.open = (uintptr_t)fake_open; sp.close = (uintptr_t)fake_close;
    sp.read = (uintptr_t)fake_read; sp.write = (uintptr_t)fake_write;
    sp.allocate = (uintptr_t)fake_open; sp.release = (uintptr_t)fake_close;
    sp.unlink = (uintptr_t)fake_close; sp.mkdir = (uintptr_t)fake_close;
    sp.boot_drive = 'A'; memcpy(sp.tag6, "6891ED", 7u);
    svc.nvm = &sp; svc.board = &board;
    FxNvmVirtualIO io;
    assert(nvm_make_io(&io));
    assert(io.open == fx_port_nvm_open && io.read == fx_port_nvm_read && io.write == fx_port_nvm_write && io.close == fx_port_nvm_close);

    /* read: header (short) + payload; bulk at aligned offsets, small head/tail */
    fill(card, 100096u, 1u); card_len = 100096u;
    reset_counters();
    uint8_t out[100096]; memset(out, 0, sizeof(out));
    int32_t fd = io.open("A:\\FENESTRA\\NVM\\6891ED\\B_10.1", 0u, 0u);
    assert(fd == 5 && open_count == 1u);
    uint32_t done = 0u;
    while (done < 96u) { uint32_t got = 0u; assert(io.read(fd, out + done, 96u - done, &got) == 0u && got > 0u && got <= 96u - done); done += got; }
    uint32_t pay = 0u;
    while (pay < 100000u) { uint32_t got = 0u; assert(io.read(fd, out + 96u + pay, 100000u - pay, &got) == 0u && got > 0u && got <= 100000u - pay); pay += got; }
    assert(memcmp(out, card, 100096u) == 0);
    assert(raw_bulk == 2u && raw_small == 3u && raw_max == 65536u && zf_owned == 0u);
    check_all_read_ops(2u);
    assert(io.close(fd) == 0u && close_count == 1u);

    /* fd reuse starts at offset 0 again */
    reset_counters();
    fd = io.open("A:\\FENESTRA\\NVM\\6891ED\\B_56.1", 0u, 0u);
    assert(fd == 5);
    uint8_t first[96]; memset(first, 0, sizeof(first)); uint32_t got = 0u;
    assert(io.read(fd, first, 96u, &got) == 0u && got == 96u && memcmp(first, card, 96u) == 0);
    assert(raw_bulk == 0u && raw_small == 1u && zf_ops_count == 0u);
    assert(io.close(fd) == 0u);

    /* untracked fd falls back to capped small reads */
    reset_counters();
    uint8_t tmp[1200]; got = 0u;
    assert(io.read(9, tmp, 1200u, &got) == 0u && got == 511u && raw_small == 1u && raw_bulk == 0u && raw_max == 511u && zf_ops_count == 0u);

    /* read error invalidates the tracked slot; later reads fall back to small */
    reset_counters();
    fd = io.open("A:\\FENESTRA\\NVM\\6891ED\\B_10.1", 0u, 0u);
    raw_err = 3u;
    assert(io.read(fd, out, 1024u, &got) == 3u && got == 0u && raw_bulk == 1u && zf_owned == 0u);
    raw_err = 0u;
    assert(io.read(fd, out, 1024u, &got) == 0u && got == 511u && raw_bulk == 1u && raw_small == 1u);
    assert(io.close(fd) == 0u);

    /* write: header + payload with short first bulk write; CVAC-only ops */
    static uint8_t wsrc[70096];
    fill(wsrc, 70096u, 2u);
    card_len = 0u; memset(card, 0, sizeof(card));
    reset_counters(); raw_short_first = 4096u;
    fd = io.open("A:\\FENESTRA\\NVM\\6891ED\\B_11.1", 0x301u, 0u);
    done = 0u;
    while (done < 96u) { uint32_t w = 0u; assert(io.write(fd, wsrc + done, 96u - done, &w, 0) == 0u && w > 0u && w <= 96u - done); done += w; }
    pay = 0u;
    while (pay < 70000u) { uint32_t w = 0u; assert(io.write(fd, wsrc + 96u + pay, 70000u - pay, &w, 0) == 0u && w > 0u && w <= 70000u - pay); pay += w; }
    assert(card_len == 70096u && memcmp(card, wsrc, 70096u) == 0);
    assert(raw_bulk >= 2u && raw_max == 65536u && zf_owned == 0u);
    check_write_ops();
    assert(io.close(fd) == 0u);

    /* write error and fallbacks */
    reset_counters(); fd = io.open("A:\\FENESTRA\\NVM\\6891ED\\B_11.1", 0x301u, 0u);
    raw_err = 4u; uint32_t w = 0u;
    assert(io.write(fd, wsrc, 1024u, &w, 0) == 4u && w == 0u && raw_bulk == 1u && zf_owned == 0u);
    raw_err = 0u; assert(io.close(fd) == 0u);
    reset_counters(); zf_mode = 1u; fd = io.open("A:\\FENESTRA\\NVM\\6891ED\\B_11.1", 0x301u, 0u);
    assert(io.write(fd, wsrc, 2048u, &w, 0) == 0u && w == 511u && raw_small == 1u && zf_ops_count == 0u);
    assert(io.close(fd) == 0u); zf_mode = 0u;

    puts("PASS nvm glue aligned read/write offset tracking and fallbacks");
    return 0;
}
'''
HARNESS_INDEX_C = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/common/port_lifecycle_tier.c"

extern unsigned zf_owned, zf_mode, zf_active_flag, zf_ops_count;
struct ZfTestOp { uint32_t op; uintptr_t p; uint32_t n; };
extern struct ZfTestOp zf_ops[64];
extern uint8_t zf_test_pool[2][65664];

#define OP_GUARD 0x40d30e58u
#define OP_IVAC  0x40d30dd0u
#define OP_CVAC  0x40d30d48u

static uint8_t card[40000];
static uint32_t card_len, fd_pos;
static unsigned open_count, close_count, raw_calls, raw_bulk, raw_small, raw_max;
static uint32_t decoded_bytes;
static uint8_t encoded_seed;
static FxPortBoardProfile board;

void *fx_port_allocate(uint32_t bytes) { return malloc(bytes ? bytes : 1u); }
void fx_port_release(void *memory) { free(memory); }
const FxPortBoardProfile *fx_port_board(void) { return &board; }
uint64_t fx_index_cache_fingerprint(const FxDiscoveredModule *entries, uint32_t count) { (void)entries; (void)count; return 42u; }
FxResult fx_index_cache_decode(const uint8_t *buf, uint32_t bytes, const uint8_t target_sha[32], uint64_t expected_fingerprint, FxIndexCacheEntry *out, uint32_t max_entries, uint32_t *count_out) {
    (void)buf; (void)target_sha; (void)expected_fingerprint; (void)out; (void)max_entries;
    decoded_bytes = bytes;
    *count_out = 1u;
    return bytes >= 64u ? FX_OK : FX_INTEGRITY;
}
FxResult fx_index_cache_encode(const FxIndexCacheEntry *entries, uint32_t count, const uint8_t target_sha[32], uint64_t dir_fingerprint, uint8_t *out, uint32_t capacity, uint32_t *bytes_out) {
    (void)entries; (void)target_sha; (void)dir_fingerprint;
    uint32_t bytes = 64u + count * 152u;
    if (bytes > capacity) return FX_BOUNDS;
    for (uint32_t i = 0u; i < bytes; ++i) out[i] = (uint8_t)((i * 7u + count + encoded_seed) & 0xffu);
    *bytes_out = bytes;
    return FX_OK;
}

int32_t fx_port_raw_card_open(const char *path, uint32_t flags, uint32_t attr) {
    (void)path; (void)flags; (void)attr;
    ++open_count; fd_pos = 0u; return 5;
}
uint32_t fx_port_raw_card_unlink(const char *p) { (void)p; return 0u; }
uint32_t fx_port_raw_card_dir_open(const char *p, int32_t *fd) { (void)p; *fd = -1; return UINT32_C(0x80000010); }
uint32_t fx_port_raw_card_dir_next(int32_t fd, void *d) { (void)fd; (void)d; return UINT32_C(0x80000030); }
uint32_t fx_port_raw_card_rename(const char *a, const char *b) { (void)a; (void)b; return 1u; }

static uint32_t fake_read(int32_t fd, void *dst, uint32_t n, uint32_t *got) {
    (void)fd;
    ++raw_calls;
    if (n > 511u) {
        assert((n % 512u) == 0u && n <= 65536u && n != 0u);
        assert(((uintptr_t)dst % 64u) == 0u);
        assert(dst == zf_test_pool[0] + 64u || dst == zf_test_pool[1] + 64u);
        ++raw_bulk;
    } else ++raw_small;
    if (n > raw_max) raw_max = n;
    uint32_t avail = card_len > fd_pos ? card_len - fd_pos : 0u;
    uint32_t take = n < avail ? n : avail;
    if (take) memcpy(dst, card + fd_pos, take);
    fd_pos += take;
    *got = take;
    return 0u;
}
static uint32_t fake_write(int32_t fd, const void *src, uint32_t n, uint32_t *done, void *arg) {
    (void)fd; (void)arg;
    ++raw_calls;
    if (n > 511u) {
        assert((n % 512u) == 0u && n <= 65536u && n != 0u);
        assert(((uintptr_t)src % 64u) == 0u);
        assert(src == zf_test_pool[0] + 64u || src == zf_test_pool[1] + 64u);
        ++raw_bulk;
    } else ++raw_small;
    if (n > raw_max) raw_max = n;
    assert(fd_pos + n <= sizeof(card));
    if (n) memcpy(card + fd_pos, src, n);
    fd_pos += n; if (fd_pos > card_len) card_len = fd_pos;
    *done = n;
    return 0u;
}
static uint32_t fake_close(int32_t fd) { (void)fd; ++close_count; return 0u; }

static void reset_counters(void) {
    open_count = close_count = raw_calls = raw_bulk = raw_small = raw_max = 0u;
    decoded_bytes = 0u; zf_ops_count = 0u;
}
static void fill(uint8_t *b, uint32_t n, uint32_t seed) {
    for (uint32_t i = 0u; i < n; ++i) b[i] = (uint8_t)((i * 37u + seed * 11u) & 0xffu);
}

int main(void) {
    zf_mode = 0u; zf_active_flag = 1u; zf_owned = 0u;
    memset(&board, 0, sizeof(board));
    board.card_read_max = 511u;
    board.card_read = (uintptr_t)fake_read;
    board.card_write = (uintptr_t)fake_write;
    board.card_close = (uintptr_t)fake_close;
    static FxPortState st;
    memset(&st, 0, sizeof(st));
    FxDiscoveredModule inv[1]; memset(inv, 0, sizeof(inv));
    uint8_t target_sha[32]; memset(target_sha, 0x5A, sizeof(target_sha));
    FxIndexCacheEntry *entries = 0;
    uint32_t count = 0u;

    fill(card, 19520u, 1u); card_len = 19520u; reset_counters();
    assert(fx_port_lifecycle_cache_load(&st, inv, 1u, target_sha, &entries, &count) == FX_OK);
    assert(entries != 0 && count == 1u && decoded_bytes == 19520u);
    assert(raw_bulk == 1u && raw_small == 1u && raw_max == 19456u && zf_owned == 0u);
    assert(zf_ops_count == 4u && zf_ops[0].op == OP_GUARD && zf_ops[1].op == OP_GUARD &&
           zf_ops[2].op == OP_IVAC && zf_ops[2].n == 19456u && zf_ops[3].op == OP_CVAC);
    assert(close_count == 1u && open_count == 1u);
    fx_port_release(entries);

    fill(card, 216u, 2u); card_len = 216u; reset_counters(); entries = 0; count = 0u;
    assert(fx_port_lifecycle_cache_load(&st, inv, 1u, target_sha, &entries, &count) == FX_OK);
    assert(entries != 0 && count == 1u && decoded_bytes == 216u);
    assert(raw_bulk == 1u && raw_small == 1u && raw_max == 19456u && zf_owned == 0u);
    assert(zf_ops_count == 4u && zf_ops[2].n == 19456u);
    fx_port_release(entries);

    static FxIndexCacheEntry table[128];
    memset(table, 0, sizeof(table)); encoded_seed = 3u;
    card_len = 0u; memset(card, 0, sizeof(card)); reset_counters();
    fx_port_lifecycle_cache_save(&st, table, 128u, target_sha, 99u);
    assert(card_len == 19520u && open_count == 1u && close_count == 1u);
    assert(raw_bulk == 1u && raw_small == 1u && raw_max == 19456u && zf_owned == 0u);
    assert(zf_ops_count == 3u && zf_ops[0].op == OP_GUARD && zf_ops[1].op == OP_GUARD &&
           zf_ops[2].op == OP_CVAC && zf_ops[2].n == 19456u);
    for (uint32_t i = 0u; i < 19520u; ++i) assert(card[i] == (uint8_t)((i * 7u + 128u + 3u) & 0xffu));

    card_len = 0u; encoded_seed = 4u; reset_counters();
    fx_port_lifecycle_cache_save(&st, table, 2u, target_sha, 99u);
    assert(card_len == 368u && raw_bulk == 0u && raw_small >= 1u && raw_max <= 511u && zf_ops_count == 0u && zf_owned == 0u);
    for (uint32_t i = 0u; i < 368u; ++i) assert(card[i] == (uint8_t)((i * 7u + 2u + 4u) & 0xffu));

    zf_mode = 1u; fill(card, 19520u, 5u); card_len = 19520u; reset_counters(); entries = 0; count = 0u;
    assert(fx_port_lifecycle_cache_load(&st, inv, 1u, target_sha, &entries, &count) == FX_OK);
    assert(entries != 0 && count == 1u && decoded_bytes == 19520u && raw_bulk == 0u && zf_ops_count == 0u && zf_owned == 0u);
    fx_port_release(entries); zf_mode = 0u;

    puts("PASS index cache aligned load/save and fallbacks");
    return 0;
}
'''

def _compiler() -> str | None:
    return shutil.which('gcc') or shutil.which('clang')


class ZfAlignedIoTests(unittest.TestCase):
    def _compile_and_run(self, harness_c: str, extra_sources: tuple[str, ...] = (), extra_flags: tuple[str, ...] = ()) -> str:
        cc = _compiler()
        if not cc:
            if os.environ.get('FENESTRA_STRICT_TESTS') == '1' or os.environ.get('FENESTRA_REQUIRE_CLANG') == '1':
                self.fail('native C compiler required')
            self.skipTest('native C compiler required')
        with tempfile.TemporaryDirectory(prefix='zf-io-') as td:
            src = Path(td) / 'harness.c'
            src.write_text(harness_c, encoding='ascii', newline='\n')
            exe = Path(td) / ('harness.exe' if os.name == 'nt' else 'harness')
            cmd = [
                cc, '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror',
                '-DFX_ZF_STREAM_TEST',
                '-I', str(ROOT / 'tests'), '-I', str(ROOT / 'include'),
                '-I', str(ROOT / 'src'), '-I', str(ROOT / 'src' / 'platform' / 'common'),
                str(ROOT / 'src' / 'zf_stream.c'),
                str(ROOT / 'src' / 'memory.c'),
                *(str(ROOT / s) for s in extra_sources),
                str(src), *extra_flags,
                '-o', str(exe),
            ]
            built = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=120)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            ran = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True, timeout=60)
            self.assertEqual(ran.returncode, 0, ran.stdout + ran.stderr)
            return ran.stdout

    def test_aligned_io_read_write_and_fallbacks(self) -> None:
        out = self._compile_and_run(HARNESS_C)
        self.assertIn('PASS zf aligned io', out)

    def test_nvm_glue_offset_tracking(self) -> None:
        out = self._compile_and_run(
            HARNESS_NVM_C,
            extra_flags=('-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections'),
        )
        self.assertIn('PASS nvm glue', out)

    def test_index_cache_aligned_load_save(self) -> None:
        if os.name == 'nt':
            self.skipTest('sys.platform Linux ELF --gc-sections harness')
        out = self._compile_and_run(
            HARNESS_INDEX_C,
            extra_flags=('-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections'),
        )
        self.assertIn('PASS index cache', out)


if __name__ == '__main__':
    unittest.main()
