#!/usr/bin/env bash
# Double-click to install Karaoke Lyrics (AU + VST3) for the current user.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
AU_DEST="$HOME/Library/Audio/Plug-Ins/Components"
VST3_DEST="$HOME/Library/Audio/Plug-Ins/VST3"

if [[ -d "$HERE/Karaoke Lyrics.component" ]]; then
  mkdir -p "$AU_DEST"
  rm -rf "$AU_DEST/Karaoke Lyrics.component"
  cp -R "$HERE/Karaoke Lyrics.component" "$AU_DEST/"
  xattr -dr com.apple.quarantine "$AU_DEST/Karaoke Lyrics.component" 2>/dev/null || true
  killall -9 AudioComponentRegistrar 2>/dev/null || true
  echo "Installed AU to $AU_DEST"
fi

if [[ -d "$HERE/Karaoke Lyrics.vst3" ]]; then
  mkdir -p "$VST3_DEST"
  rm -rf "$VST3_DEST/Karaoke Lyrics.vst3"
  cp -R "$HERE/Karaoke Lyrics.vst3" "$VST3_DEST/"
  xattr -dr com.apple.quarantine "$VST3_DEST/Karaoke Lyrics.vst3" 2>/dev/null || true
  echo "Installed VST3 to $VST3_DEST"
fi

echo ""
echo "Restart your DAW:"
echo "  - Logic Pro (AU): MIDI FX > Gamelena > Karaoke Lyrics"
echo "  - Ableton Live / Reaper / Cubase (VST3): Gamelena > Karaoke Lyrics"
