#!/bin/bash
# Builds GranularLogic as Audio Unit (for Logic Pro), VST3 and a standalone app, and installs the plug-ins.
set -e
cd "$(dirname "$0")"

if ! xcode-select -p >/dev/null 2>&1; then
  echo "Xcode Command Line Tools are needed. A dialog will open; install them, then run this script again."
  xcode-select --install
  exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
  echo "CMake is needed. Install it with Homebrew:  brew install cmake"
  echo "(or download the macOS installer from https://cmake.org/download and run:"
  echo "  sudo \"/Applications/CMake.app/Contents/bin/cmake-gui\" --install )"
  exit 1
fi

echo "==> Configuring (first run downloads JUCE, ~1 minute)"
cmake -B build -DCMAKE_BUILD_TYPE=Release
echo "==> Building (a few minutes the first time)"
cmake --build build --config Release -j "$(sysctl -n hw.ncpu)"

echo "==> Refreshing the Audio Unit cache"
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -v aumu Tmt1 Tmau | tail -3 || true

echo
echo "Done. Installed to:"
echo "  ~/Library/Audio/Plug-Ins/Components/GranularLogic.component   (Logic Pro, GarageBand)"
echo "  ~/Library/Audio/Plug-Ins/VST3/GranularLogic.vst3               (Ableton, Bitwig, Reaper, Cubase...)"
echo "  Standalone app: build/GranularLogic_artefacts/Release/Standalone/GranularLogic.app"
echo
echo "In Logic: create a Software Instrument track > Instrument slot > AU Instruments > GranularLogic > GranularLogic."
