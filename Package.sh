#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
component="build/BATape_artefacts/Release/AU/BA Tape.component"
stage=$(mktemp -d)
mkdir "$stage/root"
ditto "$component" "$stage/root/BA Tape.component"
pkgbuild --analyze --root "$stage/root" "$stage/components.plist"
/usr/libexec/PlistBuddy -c 'Set :0:BundleIsRelocatable false' "$stage/components.plist"
pkgbuild --root "$stage/root" --identifier audio.ba.tape.pkg --version 0.1.0 \
  --install-location /Library/Audio/Plug-Ins/Components \
  --component-plist "$stage/components.plist" BA-Tape-macOS.pkg
pkgutil --expand-full BA-Tape-macOS.pkg "$stage/check"
au="$stage/check/Payload/BA Tape.component"
codesign --verify --strict "$au"
lipo "$au/Contents/MacOS/BA Tape" -verify_arch x86_64 arm64
cmp "$component/Contents/MacOS/BA Tape" "$au/Contents/MacOS/BA Tape"
