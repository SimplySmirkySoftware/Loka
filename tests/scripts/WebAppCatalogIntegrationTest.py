#!/usr/bin/env python3
"""Build the real Web examples and compare each preset's catalog to artifacts.

This integration test removes and rebuilds example JS/Wasm outputs in the
preset build directories; stop browser drivers, previews, and other builds
using those directories before running it.
"""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
SKINS = [row['name'] for row in json.loads((ROOT / 'tools/style-vocab.json').read_text())['webSkins']]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--check-built', action='store_true', help='verify existing preset outputs without rebuilding')
    args = parser.parse_args()
    if not args.check_built and not all(shutil.which(tool) for tool in ('emcmake', 'emcc', 'node')):
        print('[skip] Web catalog integration requires emsdk (emcmake, emcc and node on PATH)')
        return 77
    examples = [('HelloWorld', 'LokaHelloWeb', None), ('MineSweeper', 'LokaMineWeb', None),
                ('Tutorial', 'LokaTutorialWeb', None)]
    preview_rows = []
    preview_prefixes = [('MineSweeper', 'LokaMinePreview'), ('Tutorial', 'LokaTutorialPreview')]
    for name, prefix in preview_prefixes:
        previews = ROOT / 'example' / name / 'previews'
        for source in sorted(previews.glob('*.cpp'), key=lambda path: path.name):
            if source.is_file() and source.suffix == '.cpp':
                preview_rows.append((name, f'{prefix}_{source.stem}', source.stem))
    required = {'LokaMinePreview_MineCell', 'LokaTutorialPreview_Picture'}
    required.update(f'LokaTutorialPreview_Step{step}Node' for step in range(1, 7))
    missing = required.difference(target for _, target, _ in preview_rows)
    if missing:
        raise AssertionError(f'Missing sample previews: {sorted(missing)}')
    for preset, build_dir in (('web', 'web'), ('testing-web', 'testing'), ('web-documents', 'web-documents')):
        apps = list(examples)
        if preset == 'web-documents':
            apps.append(('DocumentPage', 'LokaFieldGuideWeb', None))
        wanted = {'version': 1, 'skins': SKINS, 'apps': []}
        for name, target, stem in apps + preview_rows:
            directory = f'example/{name}'
            row = {'id': target, 'name': name, 'target': target, 'exportName': target,
                   'sourceDir': directory, 'js': f'{directory}/{target}.js'}
            if stem:
                row.update(name=f'{name} / {stem}', source=f'{directory}/previews/{stem}.cpp')
            wanted['apps'].append(row)
        binary = ROOT / 'build/wasm' / build_dir
        if not args.check_built:
            if preset == 'web-documents':
                subprocess.run(['cmake', '-S', 'tools', '-B', 'build/host-tools'], cwd=ROOT, check=True)
                subprocess.run(['cmake', '--build', 'build/host-tools', '--target', 'lrpc'], cwd=ROOT, check=True)
            subprocess.run(['emcmake', 'cmake', '--preset', preset], cwd=ROOT, check=True)
            # Remove the expected pairs first: a stale pair left by an earlier build
            # must not stand in for output that this build wrote somewhere else.
            for row in wanted['apps']:
                for suffix in ('.js', '.wasm'):
                    stale = (binary / row['js']).with_suffix(suffix)
                    if stale.exists():
                        stale.unlink()
            subprocess.run(['cmake', '--build', '--preset', preset, '-j8', '--target',
                            *[row['target'] for row in wanted['apps']]], cwd=ROOT, check=True)
        raw = (binary / 'loka-web-apps.json').read_bytes()
        text = raw.decode('utf-8')
        print(f'{preset}: {text}', end='', flush=True)
        if raw != (json.dumps(wanted, separators=(',', ':')) + '\n').encode('utf-8'):
            raise AssertionError(f'{preset}: unexpected catalog: {raw!r}')
        for row in wanted['apps']:
            js = binary / row['js']
            wasm = js.with_suffix('.wasm')
            if not js.is_file() or not wasm.is_file():
                raise AssertionError(f'{preset}: missing JS/Wasm pair for {row["id"]}')
            if row['exportName'] not in js.read_text():
                raise AssertionError(f'{preset}: factory missing from JS')
            if wasm.read_bytes()[:4] != b'\0asm':
                raise AssertionError(f'{preset}: invalid Wasm artifact')
        print(f'[pass] {preset}: exact catalog and all built JS/Wasm pairs', flush=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
