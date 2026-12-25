#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
if ! command -v cmake >/dev/null && [[ -x /Applications/CMake.app/Contents/bin/cmake ]]; then
  export PATH="/Applications/CMake.app/Contents/bin:$PATH"
fi
command -v cmake >/dev/null || { echo 'Install CMake in Applications first.'; exit 1; }
export CMAKE_BUILD_PARALLEL_LEVEL=2
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 '-DCMAKE_OSX_ARCHITECTURES=x86_64;arm64'
cmake --build build --config Release --target measure BATape_AU
ctest --test-dir build -C Release --output-on-failure
component="build/BATape_artefacts/Release/AU/BA Tape.component"
lipo "$component/Contents/MacOS/BA Tape" -verify_arch x86_64 arm64
codesign --force --sign - "$component"
codesign --verify --strict "$component"
dest="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$dest"
if [[ -d "$dest/BA Tape.component" ]]; then
  mkdir -p "$HOME/Library/Application Support/BA Tape/Backups"
  mv "$dest/BA Tape.component" "$HOME/Library/Application Support/BA Tape/Backups/$(date +%Y%m%d-%H%M%S).component"
fi
ditto "$component" "$dest/BA Tape.component"
echo "Installed BA Tape. Checking Audio Unit registration..."
sleep 3
auval -v aufx BaTp BaAu
