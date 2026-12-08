#!/bin/bash
# Installs GranularLogic (AU + VST3) for the current user and clears macOS's download quarantine.
cd "$(dirname "$0")" || exit 1
set -e
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$AU_DIR" "$VST3_DIR"

echo "Installing GranularLogic..."
rm -rf "$AU_DIR/GranularLogic.component" "$VST3_DIR/GranularLogic.vst3"
cp -R "GranularLogic.component" "$AU_DIR/"
cp -R "GranularLogic.vst3" "$VST3_DIR/"
if [ -d "GranularLogic.app" ]; then
  rm -rf "/Applications/GranularLogic.app" 2>/dev/null || true
  cp -R "GranularLogic.app" "/Applications/" 2>/dev/null || cp -R "GranularLogic.app" "$HOME/Applications/" 2>/dev/null || true
fi

# The plug-in isn't notarised by Apple, so remove the "downloaded from the internet" flag
xattr -dr com.apple.quarantine "$AU_DIR/GranularLogic.component" "$VST3_DIR/GranularLogic.vst3" 2>/dev/null || true
xattr -dr com.apple.quarantine "/Applications/GranularLogic.app" "$HOME/Applications/GranularLogic.app" 2>/dev/null || true

# Make Logic / GarageBand see the new Audio Unit
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo
echo "Done."
echo "  Audio Unit: $AU_DIR/GranularLogic.component   (Logic Pro, GarageBand)"
echo "  VST3:       $VST3_DIR/GranularLogic.vst3      (Ableton, Cubase, Bitwig, Reaper...)"
echo "  App:        /Applications/GranularLogic.app"
echo
echo "In Logic: open Settings > Plug-in Manager and click 'Reset & Rescan Selection' if it isn't listed."
