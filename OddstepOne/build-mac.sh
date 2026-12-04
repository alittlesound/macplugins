#!/bin/bash
# Builds OddstepOne (VST3, Audio Unit, CLAP) on this Mac and installs it for the current user:
#   ~/Library/Audio/Plug-Ins/VST3, .../Components, .../CLAP
# Needs the Xcode Command Line Tools (xcode-select --install) plus CMake and Ninja
# (brew install cmake ninja). The plug-ins are signed ad hoc, which is all a plug-in
# you build yourself needs: files you build are not quarantined, so Gatekeeper lets them load.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
IPLUG2_DIR="${IPLUG2_DIR:-$HERE/../iPlug2}"
IPLUG2_COMMIT=bae0ef8dae862d181e19abfbe38fcab24e36db8e   # the iPlug2 version OddstepOne is tested with
BUILD="$HERE/build-mac"
IDENTITY="${CODESIGN_IDENTITY:--}"                        # "-" = ad hoc; set to "Developer ID Application: ..." later

xcode-select -p >/dev/null 2>&1 || { echo "Install the Xcode Command Line Tools first:  xcode-select --install"; exit 1; }
for tool in cmake ninja git python3; do
  command -v "$tool" >/dev/null || { echo "$tool is missing. With Homebrew:  brew install cmake ninja"; exit 1; }
done

if [ ! -d "$IPLUG2_DIR/.git" ]; then
  echo "== Getting iPlug2"
  git clone https://github.com/iPlug2/iPlug2.git "$IPLUG2_DIR"
fi
git -C "$IPLUG2_DIR" fetch --quiet origin "$IPLUG2_COMMIT" 2>/dev/null || true
git -C "$IPLUG2_DIR" checkout --quiet "$IPLUG2_COMMIT"
if [ ! -f "$IPLUG2_DIR/Dependencies/IPlug/VST3_SDK/pluginterfaces/vst/ivstaudioprocessor.h" ]; then
  echo "== Getting the VST3 and CLAP SDKs"
  (cd "$IPLUG2_DIR/Dependencies/IPlug" && ./download-vst3-sdk.sh && ./download-clap-sdks.sh)
fi

echo "== Configuring (universal: Apple Silicon + Intel)"
cmake -G Ninja -S "$HERE" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DIPLUG2_DIR="$IPLUG2_DIR" \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  -DIPLUG_DEPLOY_PLUGINS=ON -DIPLUG_CODESIGN_IDENTITY="$IDENTITY"
echo "== Building"
cmake --build "$BUILD" --target OddstepOne-vst3 OddstepOne-au OddstepOne-clap

echo "== Checking the Audio Unit with Apple's validator"
killall -9 AudioComponentRegistrar 2>/dev/null || true
if auval -v aumi OdS1 Alts > "$BUILD/auval.log" 2>&1; then
  echo "auval: PASSED"
else
  echo "auval: FAILED - see $BUILD/auval.log"; tail -20 "$BUILD/auval.log"; exit 1
fi
echo
echo "Installed:"
ls -d ~/Library/Audio/Plug-Ins/VST3/OddstepOne.vst3 ~/Library/Audio/Plug-Ins/Components/OddstepOne.component ~/Library/Audio/Plug-Ins/CLAP/OddstepOne.clap
echo "Rescan plug-ins in your DAW (Logic: Settings > Plug-in Manager > Reset & Rescan Selection)."
