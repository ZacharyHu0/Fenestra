"""Behavioral regression tests for EN/ZH-CN/ZH-TW UI and DEV.CFG/power telemetry."""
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


def _compile_and_run(tc: unittest.TestCase, name: str, sources: list[str], code: str) -> None:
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
            str(src), *[str(ROOT / s) for s in sources],
            '-o', str(exe),
        ]
        comp = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=60)
        if comp.returncode != 0:
            raise AssertionError(f'{name} compile failed:\n{comp.stdout}\n{comp.stderr}')
        run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True, timeout=30)
        if run.returncode != 0:
            raise AssertionError(f'{name} failed (rc={run.returncode}):\n{run.stdout}\n{run.stderr}')


class TrilingualUiAndDevMonitorTests(unittest.TestCase):
    def test_about_lang_and_dev_crc_helpers(self) -> None:
        code = r'''
#include "platform/common/port_about_lang.h"
#include "platform/common/port_dev_internal.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

FxiDevState g_fxi_dev;
const FxPortBoardProfile *fx_port_board(void) { return 0; }
int32_t fx_port_raw_card_open(const char *p, uint32_t f, uint32_t a) { (void)p;(void)f;(void)a; return -1; }
uint32_t fx_port_raw_card_unlink(const char *p) { (void)p; return 0u; }
uint32_t fx_port_raw_card_rename(const char *a, const char *b) { (void)a;(void)b; return 0u; }
int fx_port_menu_ptp_active(void) { return 0; }
void fx_port_ptp_set_enabled(FxPortState *s, int e) { (void)s;(void)e; }
void fx_port_refresh_core(FxPortState *s) { (void)s; }
void *fx_port_allocate(uint32_t n) { return malloc(n); }
void fx_port_release(void *p) { free(p); }
int fxi_dev_mode_enabled(void) { return 0; }
int fxi_dev_auto_usb_enabled(void) { return 0; }
int fxi_dev_publish_all_dyn(void) { return 0; }

int main(void) {
    FxAboutState ab; memset(&ab, 0, sizeof(ab));
    const uint16_t *t = 0; uint32_t nb = 0u;
    assert(fxi_about_menu_text_lang(&ab, 0u, FXI_LANG_EN, &t, &nb) == 1 && nb > 0u);
    assert(t[0] == 'A');
    assert(fxi_about_menu_text_lang(&ab, 0u, FXI_LANG_ZH_CN, &t, &nb) == 1 && t[0] == 0x5173u);
    assert(fxi_about_menu_text_lang(&ab, 0u, FXI_LANG_ZH_TW, &t, &nb) == 1 && t[0] == 0x95dcu);
    FxPortAboutInfo pa = { .port_version = "1.0", .port_tag = "zf", .port_author = "Tester", .port_copyright = "Copyright", .route_count = 1u };
    fxi_about_select_doc_v4_lang(&ab, FX_ABOUT_DOC_FENESTRA, "Nikon Zf", "C 3.01", 60301u, &pa, FXI_LANG_EN);
    assert(ab.doc_bytes > 0u && strstr(ab.doc_buf, "Nikon Zf") != 0);
    fxi_about_select_doc_v4_lang(&ab, FX_ABOUT_DOC_LICENSE, "Nikon Zf", "C 3.01", 60301u, &pa, FXI_LANG_ZH_CN);
    assert(ab.doc_bytes > 0u && strstr(ab.doc_buf, "PolyForm") != 0);
    char pbuf[40]; fxi_dev_cfg_path(pbuf, "DEV.CFG");
    assert(strcmp(pbuf, "A:\\FENESTRA\\DEV.CFG") == 0);
    FxiDevCfg cfg; memset(&cfg, 0, sizeof(cfg));
    cfg.magic = FXI_DEV_CFG_MAGIC; cfg.version = FXI_DEV_CFG_VER; cfg.record_id = 60301u;
    cfg.dev_mode = 1u; cfg.auto_usb = 1u;
    uint32_t c1 = fxi_dev_crc32((const uint8_t *)&cfg, 20u);
    cfg.auto_usb = 0u;
    uint32_t c2 = fxi_dev_crc32((const uint8_t *)&cfg, 20u);
    assert(c1 != c2);
    return 0;
}
'''
        _compile_and_run(self, 'tri-about-crc', [
            'src/memory.c', 'src/zf_stream.c', 'src/platform/common/port_dev_cfg_csv.c',
        ], code)

    def test_lang_default_en_and_switch(self) -> None:
        code = r'''
#include "internal/ui_lang_internal.h"
#include "internal/native_ui_internal.h"
#include <assert.h>

/* Minimal host stubs for unrelated native_ui_values.c references */
int fxi_ui_try_lock(FxPlatformOwner *o) { (void)o; return 1; }
void fxi_ui_unlock(FxPlatformOwner *o) { (void)o; }
FxResult fx_native_ui_routes_prepare(FxNativeUi *u, uint32_t c, FxNativeRowProgram *pending[FX_UI_CONTROLS]) { (void)u;(void)c;(void)pending; return FX_OK; }
void fx_native_ui_routes_commit(FxNativeUi *u, FxNativeRowProgram *pending[FX_UI_CONTROLS]) { (void)u;(void)pending; }
void fx_native_ui_routes_abort(FxNativeUi *u, FxNativeRowProgram *pending[FX_UI_CONTROLS]) { (void)u;(void)pending; }
uint64_t fx_native_ui_window_focus(const FxNativeUi *u) { (void)u; return 0u; }
void fx_native_ui_window_restore(FxNativeUi *u, uint64_t f) { (void)u;(void)f; }
FxResult fx_native_ui_reader_refresh(FxNativeUi *u, uint32_t *c) { (void)u;(void)c; return FX_EMPTY; }
int fx_native_ui_reader_current(const FxNativeUi *u) { (void)u; return 0; }
int fx_native_ui_editor_current(const FxNativeUi *u) { (void)u; return 0; }
int fx_native_ui_reader_text(FxNativeUi *u, uint32_t id, const uint16_t **o, uint32_t *b) { (void)u;(void)id;(void)o;(void)b; return 0; }
int fx_native_ui_reader_enabled(const FxNativeUi *u, uint32_t opt) { (void)u;(void)opt; return 0; }
FxResult fx_ui_snapshot_layout(FxPlatformOwner *o, FxUiControl *out, uint32_t cap, uint32_t *cnt, uint32_t *rev, uint32_t *ver, uint8_t *ord) { (void)o;(void)out;(void)cap;(void)cnt;(void)rev;(void)ver;(void)ord; return FX_EMPTY; }
FxResult fxi_ui_get_label_text_locked(FxPlatformOwner *o, uint32_t id, char l[FX_UI_TEXT_V2], char v[FX_UI_TEXT_V2]) { (void)o;(void)id;(void)l;(void)v; return FX_EMPTY; }
FxResult fxi_ui_get_option_text_locked(FxPlatformOwner *o, uint32_t id, uint32_t idx, char out[FX_UI_TEXT_V2]) { (void)o;(void)id;(void)idx;(void)out; return FX_EMPTY; }
FxResult fx_native_ui_recover_page(FxNativeUi *u, uint32_t p) { (void)u;(void)p; return FX_EMPTY; }
void fxi_native_ui_reflow_controls(FxNativeUi *u, uint32_t *ch) { (void)u;(void)ch; }
void fxi_native_ui_refresh_row_texts(FxNativeUi *u, uint32_t i) { (void)u;(void)i; }
uint32_t fx_native_ui_page_open(void *p) { (void)p; return 1u; }

int main(void) {
    assert(fxi_ui_lang_or_en() == FXI_LANG_EN);
    fxi_ui_set_lang_mode(FXI_LANG_ZH_CN);
    assert(fxi_ui_lang_or_en() == FXI_LANG_ZH_CN);
    fxi_ui_set_lang_mode(FXI_LANG_ZH_TW);
    assert(fxi_ui_lang_or_en() == FXI_LANG_ZH_TW);
    fxi_ui_set_lang_mode(99u);
    assert(fxi_ui_lang_or_en() == FXI_LANG_EN);
    return 0;
}
'''
        _compile_and_run(self, 'tri-lang-def', ['src/native_ui_values.c', 'src/memory.c'], code)


if __name__ == '__main__':
    unittest.main()
