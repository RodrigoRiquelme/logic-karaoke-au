#!/usr/bin/env bash
# Double-click to install Karaoke Lyrics for the current user.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DEST="$HOME/Library/Audio/Plug-Ins/Components"

mkdir -p "$DEST"
rm -rf "$DEST/Karaoke Lyrics.component"
cp -R "$HERE/Karaoke Lyrics.component" "$DEST/"
# Plugin is not notarized: remove the download quarantine flag so Logic can load it.
xattr -dr com.apple.quarantine "$DEST/Karaoke Lyrics.component" 2>/dev/null || true
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo "Installed to $DEST"
echo "Restart Logic Pro, then find it under MIDI FX > Gamelena > Karaoke Lyrics."
