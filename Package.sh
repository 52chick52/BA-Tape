#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
component="${1:-build/BAClip_artefacts/Release/AU/BA Clip.component}"
binary="Contents/MacOS/BA Clip"
destination="Library/Audio/Plug-Ins/Components/BA Clip.component"
pkg=BA-Clip-Intel.pkg
test -f "$component/$binary"
codesign --verify --strict "$component"
lipo "$component/$binary" -verify_arch x86_64
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/root/$(dirname "$destination")"
ditto "$component" "$stage/root/$destination"
pkgbuild --analyze --root "$stage/root" "$stage/components.plist"
python3 - "$stage" "$destination" <<'PY'
import sys, plistlib
from pathlib import Path
stage, path = Path(sys.argv[1]), Path(sys.argv[2])
meta = plistlib.loads((stage/'root'/path/'Contents/Info.plist').read_bytes())
assert meta['CFBundleIdentifier'] == 'audio.ba.clip'
assert meta['CFBundleExecutable'] == 'BA Clip'
assert meta['CFBundleShortVersionString'] == '0.1.0'
component, = meta['AudioComponents']
assert (component['type'], component['subtype'], component['manufacturer']) == ('aufx','BaCl','BaAu')
manifest = stage/'components.plist'
bundles = plistlib.loads(manifest.read_bytes())
assert any(Path(b['RootRelativeBundlePath']) == path for b in bundles)
for b in bundles:
    b['BundleIsRelocatable'] = False
manifest.write_bytes(plistlib.dumps(bundles))
PY
pkgbuild --root "$stage/root" --identifier audio.ba.clip.pkg --version 0.1.0 \
  --install-location / --component-plist "$stage/components.plist" "$pkg"
pkgutil --payload-files "$pkg" > "$stage/files"
python3 - "$stage/files" "$destination" <<'PY'
from pathlib import Path
import sys
au = Path(sys.argv[2])
files = {Path(x) for x in Path(sys.argv[1]).read_text().splitlines()}
assert au/'Contents/MacOS/BA Clip' in files
assert all(p == au or p in au.parents or au in p.parents for p in files)
PY
pkgutil --expand-full "$pkg" "$stage/check"
au="$stage/check/Payload/$destination"
codesign --verify --strict "$au"
cmp "$component/$binary" "$au/$binary"
shasum -a 256 "$pkg" > SHA256SUMS.txt
