"""Behavioral regression tests for PR 1 stability fixes and FPB1/BOOTPKG support."""
from __future__ import annotations

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT / 'tests') not in sys.path:
    sys.path.insert(0, str(ROOT / 'tests'))
from _native_runner import default_tmp_root  # noqa: E402


def _compile_and_run(tc: unittest.TestCase, name: str, sources: list[str], code: str,
                     *, extra_flags: list[str] | None = None) -> None:
    cc = shutil.which('clang') or shutil.which('gcc')
    if not cc:
        if os.environ.get('FENESTRA_STRICT_TESTS') == '1' or os.environ.get('FENESTRA_REQUIRE_CLANG') == '1':
            tc.fail('host C compiler unavailable')
        tc.skipTest('host C compiler unavailable')
    tmp_root = default_tmp_root()
    tmp_root.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=f'{name}-', dir=tmp_root) as tmp:
        td = Path(tmp)
        src = td / 't.c'
        exe = td / ('t.exe' if os.name == 'nt' else 't')
        src.write_text(code, encoding='utf-8', newline='\n')
        cmd = [
            cc, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
            '-D_CRT_SECURE_NO_WARNINGS',
            '-I', str(ROOT / 'include'), '-I', str(ROOT / 'src'),
            *(extra_flags or []),
            str(src), *[str(ROOT / s) for s in sources],
            '-o', str(exe),
        ]
        comp = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=60)
        if comp.returncode != 0:
            raise AssertionError(f'{name} compile failed:\n{comp.stdout}\n{comp.stderr}')
        run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True, timeout=30)
        if run.returncode != 0:
            raise AssertionError(f'{name} failed (rc={run.returncode}):\n{run.stdout}\n{run.stderr}')


class ZfStabilityAndBootPkgTests(unittest.TestCase):
    def test_safe_format_exfat_lfn_and_lut_deny(self) -> None:
        code = r'''
#include "fenestra_safe_format.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static int g_has_long = 1;
static int g_has_sfn = 1;
static int g_cursor = 0;
static int g_unlinked_long = 0;
static int g_unlinked_sfn = 0;
static int g_unlinked_bad = 0;

static void write_u16le(uint8_t *dst, const char *ascii) {
    size_t i = 0u;
    for (; ascii[i]; ++i) { dst[i * 2u] = (uint8_t)ascii[i]; dst[i * 2u + 1u] = 0u; }
    dst[i * 2u] = 0u; dst[i * 2u + 1u] = 0u;
}
static int sf_enabled(void) { return 1; }
static void *sf_alloc(uint32_t n, uint32_t f) { (void)f; return malloc(n); }
static void sf_free(void *p) { free(p); }
static uint32_t sf_dopen(const char *p, int32_t *fd) {
    if (!strcmp(p, "A:\\FENESTRA")) { *fd = 1; return 0u; }
    if (!strcmp(p, "A:\\DCIM")) { g_cursor = 0; *fd = 2; return 0u; }
    if (!strcmp(p, "A:\\")) { *fd = 3; return 0u; }
    return FX_SAFE_FORMAT_MISSING;
}
static uint32_t sf_dnext(int32_t fd, void *entry) {
    uint8_t *raw = (uint8_t *)entry;
    memset(raw, 0, 0x220u);
    if (fd == 2) {
        while (g_cursor < 2) {
            int cur = g_cursor++;
            if (cur == 0 && g_has_long) {
                /* exFAT truncated SFN with exact narrow UTF-16LE LFN */
                memcpy(raw, "._DSC_00.JPG", 13u);
                write_u16le(raw + 14u, "._DSC_0001.JPG");
                raw[0x20e] = 0x20u;
                return 0u;
            }
            if (cur == 1 && g_has_sfn) {
                /* CJK LFN (>0xFF) must fall back to ASCII 8.3 SFN */
                memcpy(raw, "PHOTO~1.JPG", 12u);
                raw[14u] = 0x2d; raw[15u] = 0x4e; /* U+4E2D */
                raw[0x20e] = 0x20u;
                return 0u;
            }
        }
    }
    return FX_SAFE_FORMAT_DIR_END;
}
static uint32_t sf_dclose(int32_t fd) { (void)fd; return 0u; }
static uint32_t sf_unlink(const char *p) {
    if (!strcmp(p, "A:\\DCIM\\._DSC_0001.JPG")) { g_has_long = 0; g_unlinked_long = 1; }
    else if (!strcmp(p, "A:\\DCIM\\PHOTO~1.JPG")) { g_has_sfn = 0; g_unlinked_sfn = 1; }
    else g_unlinked_bad = 1;
    return 0u;
}
static uint32_t sf_rmdir(const char *p) { (void)p; return 0u; }
static uint32_t sf_mkdir(const char *p) { (void)p; return 0u; }
static uint32_t sf_setattr(const char *p, uint32_t a) { (void)p; (void)a; return 0u; }

int main(void) {
    static const char *const dirs[] = { "A:\\DCIM", "A:\\LUT" };
    assert(fx_safe_format_path_allowed_drive("A:\\DCIM\\100NC_ZF", 'A', dirs, 2u) == 1);
    assert(fx_safe_format_path_allowed_drive("A:\\LUT\\film.cube", 'A', dirs, 2u) == 0);
    assert(fx_safe_format_path_allowed_drive("A:\\lut", 'A', dirs, 2u) == 0);
    static const char *const dcim_only[] = { "A:\\DCIM" };
    FxSafeFormatIO io = { sf_enabled, sf_alloc, sf_free, sf_dopen, sf_dnext, sf_dclose,
                          sf_unlink, sf_rmdir, sf_mkdir, sf_setattr, dcim_only, 1u, 'A' };
    uint32_t st = 99u;
    assert(fx_safe_format_handle(&io, "A:", &st) == 1 && st == 0u);
    assert(g_unlinked_long == 1 && g_unlinked_sfn == 1 && g_unlinked_bad == 0);
    return 0;
}
'''
        _compile_and_run(self, 'zf-sf', ['src/card_safe_format.c', 'src/memory.c'], code)

    def test_startup_disarm_settled_and_clean_shutdown(self) -> None:
        code = r'''
#include "fenestra_startup.h"
#include <assert.h>
#include <string.h>

extern FxResult fxi_startup_disarm_settled(FxStartup *s, const FxStartupIO *io);

typedef struct { uint8_t flag[64]; int flag_on; uint8_t slot[2][64]; int slot_on[2]; } MemFs;
static FxResult m_read(void *ctx, uint32_t id, uint8_t *out, uint32_t cap, uint32_t *got) {
    MemFs *fs = ctx;
    if (id == FX_STARTUP_FLAG) {
        if (!fs->flag_on) return FX_EMPTY;
        if (cap < 64u) return FX_BOUNDS;
        memcpy(out, fs->flag, 64u); *got = 64u; return FX_OK;
    }
    uint32_t idx = (id == FX_STARTUP_CFG0) ? 0u : 1u;
    if (!fs->slot_on[idx]) return FX_EMPTY;
    if (cap < 64u) return FX_BOUNDS;
    memcpy(out, fs->slot[idx], 64u); *got = 64u; return FX_OK;
}
static FxResult m_create(void *ctx, uint32_t id, const uint8_t *data, uint32_t bytes) {
    MemFs *fs = ctx;
    if (bytes != 64u) return FX_BOUNDS;
    if (id == FX_STARTUP_FLAG) { memcpy(fs->flag, data, 64u); fs->flag_on = 1; return FX_OK; }
    uint32_t idx = (id == FX_STARTUP_CFG0) ? 0u : 1u;
    memcpy(fs->slot[idx], data, 64u); fs->slot_on[idx] = 1; return FX_OK;
}
static FxResult m_remove(void *ctx, uint32_t id) {
    MemFs *fs = ctx;
    if (id == FX_STARTUP_FLAG) fs->flag_on = 0;
    else fs->slot_on[(id == FX_STARTUP_CFG0) ? 0u : 1u] = 0;
    return FX_OK;
}

int main(void) {
    MemFs fs; memset(&fs, 0, sizeof(fs));
    FxStartupIO io = { &fs, m_read, m_create, m_remove };
    FxStartup s;
    fx_startup_init(&s, 0);
    assert(fx_startup_inspect(&s, &io) == FX_OK);
    assert(fx_startup_configure(&s, &io, FX_STARTUP_AUTO) == FX_OK);
    assert(fx_startup_arm(&s, &io, 456u) == FX_OK);
    assert(fs.flag_on == 1 && s.owned == 1u);
    fx_startup_running(&s);
    assert(fxi_startup_disarm_settled(&s, &io) == FX_OK);
    assert(fs.flag_on == 0 && s.owned == 0u);
    /* Subsequent clean shutdown must still succeed cleanly when already disarmed. */
    assert(fx_startup_clean_shutdown(&s, &io, 1) == FX_OK);
    assert(s.phase == FX_STARTUP_STOPPED);
    /* Tampered foreign flag must fail closed. */
    fs.flag_on = 1; fs.flag[0] ^= 0xffu; s.owned = 1u; s.phase = FX_STARTUP_RUNNING;
    assert(fxi_startup_disarm_settled(&s, &io) == FX_INTEGRITY);
    return 0;
}
'''
        _compile_and_run(self, 'zf-disarm', ['src/startup.c', 'src/memory.c', 'src/sha256.c'], code)

    def test_native_menu_sanitizes_unstyled_template_row(self) -> None:
        code = r'''
#include "fenestra_native_menu.h"
#include <assert.h>
#include <string.h>

static void dummy_fn(void) {}

int main(void) {
    uint8_t header[272]; memset(header, 0, sizeof(header));
    FxNativeRow tmpl; memset(&tmpl, 0, sizeof(tmpl));
    tmpl.word[1] = 0x1234u; tmpl.word[4] = 0x225du | 0x8000u; tmpl.word[5] = 0x5678u;
    FxNativeEvent nav[2]; memset(nav, 0, sizeof(nav));
    nav[0].event = 1u; nav[1].event = 0xffffu;
    FxNativeDescriptor desc = { .header = (uintptr_t)header, .count = 1u };
    FxNativePage page = { 0 }; page.descriptor = (uintptr_t)&desc;
    FxNativeMenuProfile prof = {
        .page = &page, .row = &tmpl, .navigation = nav, .terminal = 0xffffu,
        .back_event = 2u, .select_events = {1u, 0u, 0u, 0u}, .stay = 100u, .back = 101u,
    };
    FxNativeEntry ent = { 500u, 0x7ff5u, 1u, 1u, (uintptr_t)dummy_fn, 102u };
    uintptr_t cbs[5] = { (uintptr_t)dummy_fn, (uintptr_t)dummy_fn, (uintptr_t)dummy_fn,
                         (uintptr_t)dummy_fn, (uintptr_t)dummy_fn };
    FxNativeMenu menu; memset(&menu, 0, sizeof(menu));
    assert(fx_native_menu_build(&menu, &prof, 10u, 400u, &ent, 1u, cbs) == FX_OK);
    assert(menu.rows[0].word[1] == 0xffffu);
    assert(menu.rows[0].word[2] == 65535u);
    assert(menu.rows[0].word[5] == 0xffffu);
    assert(menu.rows[0].word[4] == (0x8000u | 0x40u | 1u));
    return 0;
}
'''
        _compile_and_run(self, 'zf-menu', ['src/native_menu.c', 'src/memory.c'], code)

    def test_bootpkg_container_validate_and_find(self) -> None:
        code = r'''
#include "fxi_zf_bootpkg.h"
#include <assert.h>
#include <string.h>

int main(void) {
    uint8_t buf[1024]; memset(buf, 0, sizeof(buf));
    uint8_t sha[32]; memset(sha, 0x5a, sizeof(sha));
    FxiZfBootPkgHeader h; memset(&h, 0, sizeof(h));
    memcpy(h.magic, FXI_ZF_BOOTPKG_MAGIC, 8u);
    h.version = FXI_ZF_BOOTPKG_VERSION;
    h.header_bytes = sizeof(h);
    h.entry_bytes = sizeof(FxiZfBootPkgEntry);
    h.entry_count = 1u;
    h.data_offset = 512u;
    h.total_bytes = 1024u;
    memcpy(h.target_sha256, sha, 32u);
    memcpy(buf, &h, sizeof(h));
    FxiZfBootPkgEntry e; memset(&e, 0, sizeof(e));
    memcpy(e.name, "zfm_af.wlm", 11u);
    e.kind = FXI_ZF_BOOTPKG_KIND_WLM;
    e.offset = 512u; e.bytes = 16u;
    memcpy(buf + 512u, "0123456789abcdef", 16u);
    e.crc32 = fxi_zf_hw_crc32(buf + 512u, 16u);
    memcpy(buf + sizeof(h), &e, sizeof(e));
    uint32_t dcrc = fxi_zf_crc32_step(UINT32_C(0xffffffff), buf, 24u);
    dcrc = ~fxi_zf_crc32_step(dcrc, buf + 32u, 512u - 32u);
    uint32_t bcrc = fxi_zf_hw_crc32(buf + 512u, 512u);
    memcpy(buf + 24u, &dcrc, 4u);
    memcpy(buf + 28u, &bcrc, 4u);
    assert(fxi_zf_bootpkg_validate(buf, 1024u, sha, 0, 0) == 1);
    assert(fxi_zf_bootpkg_find(buf, "ZFM_AF.WLM", FXI_ZF_BOOTPKG_KIND_WLM) != 0);
    /* Bad SHA and corrupted body byte must fail closed. */
    sha[0] ^= 1u;
    assert(fxi_zf_bootpkg_validate(buf, 1024u, sha, 0, 0) == 0);
    sha[0] ^= 1u;
    buf[512u] ^= 0xffu;
    assert(fxi_zf_bootpkg_validate(buf, 1024u, sha, 0, 0) == 0);
    return 0;
}
'''
        _compile_and_run(self, 'zf-bootpkg', ['src/memory.c'], code)


if __name__ == '__main__':
    unittest.main()
