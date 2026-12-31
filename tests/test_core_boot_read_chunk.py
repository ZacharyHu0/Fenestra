"""Regression tests: per-target port.CARD_READ_MAX reaches the shared Core build (BOOT.BIN)."""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'host'))
sys.path.insert(0, str(ROOT / 'emulation'))

from _native_runner import default_tmp_root
import build_card_fenestra as bcf
import build_dist


class CoreCardReadChunkTests(unittest.TestCase):
    def test_zf_module_off_on_uses_live_card_limit(self) -> None:
        cc = shutil.which('gcc') or shutil.which('clang')
        if not cc:
            if os.environ.get('FENESTRA_STRICT_TESTS') == '1' or os.environ.get('FENESTRA_REQUIRE_CLANG') == '1':
                self.fail('native C compiler required')
            self.skipTest('native C compiler required')
        profile = json.loads((ROOT / 'targets/zf-c301.json').read_text(encoding='utf-8'))
        limit = int(profile['port']['CARD_READ_MAX'])
        self.assertEqual(limit, 511)
        sources = ('module_manager module sha256 platform platform_bindings platform_ui_events '
                   'platform_ui_snapshot platform_ui_store binding_store services slot_pool '
                   'capacity accounting ui_document text_fit memory').split()
        with tempfile.TemporaryDirectory(prefix='zf-toggle-', dir=default_tmp_root()) as td:
            exe = Path(td) / 'toggle.exe'
            subprocess.run([cc, '-std=c11', '-O1', '-Iinclude', 'tests/zf_module_toggle.c',
                            *(f'src/{name}.c' for name in sources), '-o', str(exe)],
                           cwd=ROOT, check=True, timeout=90)
            # Uncapped transport, simulated Zf failure, normal LFN, SFN with short reads,
            # and a damaged package which must never be renamed back to .wlm.
            for case in [(0, 0, 0, 0), (0, 1, 0, 0), (limit, 1, 0, 0),
                         (limit, 1, 1, 0), (limit, 1, 0, 1)]:
                with self.subTest(case=case):
                    r = subprocess.run([str(exe), 'modules/demo/zf-demo.wlm', profile['module_identity'],
                                        *map(str, case)], cwd=ROOT, capture_output=True, text=True, timeout=15)
                    self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_core_defines_include_boot_read_chunk_only_when_positive(self) -> None:
        base = bcf.core_defines()
        self.assertIn('FX_UNIVERSAL_CORE=1', base)
        self.assertNotIn('FX_BOOT_READ_CHUNK=511u', base)
        self.assertIn('FX_BOOT_READ_CHUNK=511u', bcf.core_defines(511))
        self.assertIn('FX_BOOT_READ_CHUNK=511u', bcf.core_defines('511'))
        self.assertEqual(bcf.core_defines(0), base)
        with self.assertRaises(ValueError):
            bcf.core_defines(-1)

    def test_build_dist_applies_strictest_card_read_max_to_shared_core(self) -> None:
        cases = ((('zf-c301',), 511), (('zr-c110',), None), (('zr-c110', 'zf-c301'), 511))
        for targets, expected in cases:
            captured = {}

            def fake_core(out, **kwargs):
                captured.update(kwargs)
                boot = Path(out) / 'FENESTRA' / 'BOOT.BIN'
                boot.parent.mkdir(parents=True, exist_ok=True)
                raw = b'core'
                boot.write_bytes(raw)
                return {'abi': 4, 'core_abi_sha256': '0' * 64, 'core_sha256': '1' * 64,
                        'core_bytes': len(raw), 'boot_bytes': len(raw), 'rx_bytes': len(raw),
                        'rw_mem_bytes': 0, 'total_mem_bytes': len(raw), 'reloc_count': 0,
                        'export_count': 0, 'entry': 0}

            def fake_port(target, _fw, _core_dir, out, **_kwargs):
                tag = target.replace('-', '').upper()[:6]
                port = Path(out) / 'FENESTRA' / 'PORTS' / f'P_{tag}.BIN'
                port.parent.mkdir(parents=True, exist_ok=True)
                raw = b'port'
                port.write_bytes(raw)
                return {'target': target, 'firmware_tag': tag,
                        'boot_file': 'FENESTRA/BOOT.BIN',
                        'boot_sha256': hashlib.sha256(b'core').hexdigest(),
                        'port_file': f'FENESTRA/PORTS/P_{tag}.BIN',
                        'port_bytes': len(raw), 'port_rx_bytes': len(raw), 'port_rw_mem_bytes': 0,
                        'port_sha256': hashlib.sha256(raw).hexdigest(),
                        'port_total_mem_bytes': len(raw), 'port_reloc_count': 0,
                        'port_core_imports': 0, 'veneer_island_bytes': 0, 'routes': 0,
                        'safe_format_protection': True, 'nvm_persistence_guard': True}

            def fake_loader(target, _fw, out, **_kwargs):
                out = Path(out)
                out.mkdir(parents=True, exist_ok=True)
                raw = b'ldr'
                name = f'loader-{target}.zplugin'
                (out / name).write_bytes(raw)
                return {'target': target, 'boot_drive': 'A', 'loader_abi': 3,
                        'boot_file': 'FENESTRA/BOOT.BIN', 'zplugin_file': name,
                        'zplugin_bytes': len(raw), 'zplugin_sha256': hashlib.sha256(raw).hexdigest(),
                        'zplugin_records': 1, 'zplugin_touched_units': [1], 'loader_bytes': 3,
                        'loader_capacity': 8192, 'loader_headroom_bytes': 8189}

            with tempfile.TemporaryDirectory(prefix='fx-core-chunk-', dir=str(default_tmp_root())) as td:
                base = Path(td)
                fw = base / 'fw.bin'
                fw.write_bytes(b'fw')
                with mock.patch.object(build_dist, 'build_card_core', side_effect=fake_core), \
                     mock.patch.object(build_dist, 'build_card_port', side_effect=fake_port), \
                     mock.patch.object(build_dist, 'build_loader', side_effect=fake_loader):
                    manifest = build_dist.build_dist({t: fw for t in targets}, base / 'dist',
                                                     include_embedded=False)
            if expected is None:
                self.assertNotIn('card_read_chunk', captured)
            else:
                self.assertEqual(captured.get('card_read_chunk'), expected)
            self.assertEqual(manifest.get('core_card_read_chunk'), expected or 0)


if __name__ == '__main__':
    unittest.main()
