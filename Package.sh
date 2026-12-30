#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
build="${1:-build}"
dest="Library/Audio/Plug-Ins/Components"
# The Sequoia check still builds the pair. The Intel update ships Phase alone
# with a separate receipt and never stages the existing Gang component.
case "${2:-both}" in
  phase) names=(Phase); pkg=BA-Phase-Intel.pkg; receipt=audio.ba.phase.pkg ;;
  both)  names=(Phase Gang); pkg=BA-Align-Intel.pkg; receipt=audio.ba.align.pkg ;;
  *) echo "Expected phase or both" >&2; exit 2 ;;
esac
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/root/$dest"
for name in "${names[@]}"; do
  au="$build/BA${name}_artefacts/Release/AU/BA $name.component"
  binary="Contents/MacOS/BA $name"
  codesign --verify --strict "$au"
  lipo "$au/$binary" -verify_arch x86_64
  ditto "$au" "$stage/root/$dest/BA $name.component"
done
pkgbuild --analyze --root "$stage/root" "$stage/components.plist"
python3 - "$stage" "$dest" "${names[@]}" <<'PY'
import sys, plistlib
from pathlib import Path
stage, base = map(Path, sys.argv[1:3])
manifest = stage/'components.plist'
bundles = plistlib.loads(manifest.read_bytes())
expected = {'Phase': ('BaPh', '0.1.1'), 'Gang': ('BaGn', '0.1.0')}
for name in sys.argv[3:]:
    code, version = expected[name]
    path = base/f'BA {name}.component'
    meta = plistlib.loads((stage/'root'/path/'Contents/Info.plist').read_bytes())
    assert meta['CFBundleIdentifier'] == 'audio.ba.' + name.lower()
    assert meta['CFBundleExecutable'] == f'BA {name}'
    assert meta['CFBundleShortVersionString'] == version
    component, = meta['AudioComponents']
    assert (component['type'], component['subtype'], component['manufacturer']) == ('aufx',code,'BaAu')
    assert any(Path(b['RootRelativeBundlePath']) == path for b in bundles)
for b in bundles:
    b['BundleIsRelocatable'] = False
manifest.write_bytes(plistlib.dumps(bundles))
PY
pkgbuild --root "$stage/root" --identifier "$receipt" --version 0.1.1 \
  --install-location / --component-plist "$stage/components.plist" "$pkg"
pkgutil --payload-files "$pkg" > "$stage/files"
python3 - "$stage/files" "$dest" "${names[@]}" <<'PY'
from pathlib import Path
import sys
base = Path(sys.argv[2])
files = {Path(x) for x in Path(sys.argv[1]).read_text().splitlines()}
aus = [base/f'BA {name}.component' for name in sys.argv[3:]]
for au in aus:
    assert au/'Contents/MacOS'/au.stem in files
assert all(any(p == au or p in au.parents or au in p.parents for au in aus) for p in files)
PY
pkgutil --expand-full "$pkg" "$stage/check"
for name in "${names[@]}"; do
  au="$build/BA${name}_artefacts/Release/AU/BA $name.component"
  binary="Contents/MacOS/BA $name"
  check="$stage/check/Payload/$dest/BA $name.component"
  codesign --verify --strict "$check"
  cmp "$au/$binary" "$check/$binary"
done
shasum -a 256 "$pkg" > SHA256SUMS.txt
