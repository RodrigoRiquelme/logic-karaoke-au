# Karaoke Lyrics — AU & VST3 Plugin for Logic Pro and DAWs

MIDI FX plugin (Audio Unit + VST3) that shows `.lrc` lyrics karaoke-style, synced to your DAW's playhead — with a wireless iPad/iPhone teleprompter, built-in songwriter editor, and playlist mode.

[![Get Signed Installer (AU + VST3)](https://img.shields.io/badge/Download_Signed_Installer_(AU_%2B_VST3)-macOS_Universal-1f7a73?style=for-the-badge&logo=apple&logoColor=white)](https://buy.polar.sh/polar_cl_NFDcTICAYvad0ifYJNdFHRyxF7WS78T6BSYtX161g33)

![Karaoke Lyrics plugin in Logic Pro](docs/images/plugin-karaoke-view.jpg)

## Install (pre-built, signed & Apple-notarized)
1. Get `KaraokeLyrics-macOS-<version>.zip` from [**Polar (Gamelena)**](https://buy.polar.sh/polar_cl_NFDcTICAYvad0ifYJNdFHRyxF7WS78T6BSYtX161g33) *(supports development and saves you from compiling from source)* and unzip it.
2. Double-click **Install.command**. It installs both the **AU** (Logic Pro / MainStage) and **VST3** (Ableton Live, Reaper, Cubase, Studio One).
3. Restart your DAW. Universal binary (Apple Silicon + Intel), macOS 11+, Apple-notarized.

## Release a new version (maintainers)
```bash
scripts/package.sh v0.3.0        # local: universal build + tests + dist/*.zip
git tag v0.3.0 && git push origin v0.3.0  # CI builds, signs & notarizes into a private draft release
```

## Build
```bash
brew install cmake
cmake -B build -G Xcode
cmake --build build --config Release --target KaraokeLyrics_AU KaraokeLyrics_VST3   # auto-copies AU & VST3 to ~/Library/Audio/Plug-Ins
./build/Release/karaoke_tests 2>/dev/null || cmake --build build --config Release --target karaoke_tests
auval -v aumi Krok Gmln
```

## Use in Logic
1. Any software-instrument track → **MIDI FX** slot → *Audio Units → Gamelena → Karaoke Lyrics*.

   ![Selecting Gamelena Karaoke Lyrics in Logic Pro MIDI FX](docs/images/logic-midi-fx-menu.jpg)
2. **Load .lrc**, **Paste**, **drag-and-drop** a `.lrc`/`.txt` file onto the window, or click **Edit** to write lyrics from scratch. Lyrics are saved inside the Logic project.
   In **Edit** mode: use **+ Line ▶** (`Cmd+Return`) to add a new timestamped line at Logic's playhead, **Stamp ▶** (`Cmd+T`) to time the current line, or type plain lyrics and click **Tap Sync** right away. **Done** (`Cmd+S`) applies changes (undoable with `Cmd+Z`).
3. Scroll (wheel/trackpad) over the lyrics to browse; Logic is not moved. Click **Follow playhead** or press play to return.
4. **Offset** shifts lyrics (positive = earlier). **Size** scales the text. The window is resizable.
5. No timestamps? Press **Tap Sync**, play the song, and press **TAP** / space at the start of each line
   (Backspace = undo, Esc = cancel). Press **Finish**, then **Save .lrc** to export.
6. Lyrics drift later in the song? Stop where the last correct line is showing (yellow) and press **Tap from here**:
   that line stays as it is. The boxed TAP line in the centre is the one you are setting: tap when it starts (▲ ▼ or arrow keys pick another start line). Stop any time; Cmd+Z undoes it.

## Playlist mode (optional)
Tick **Playlist** (top-right) to build one LRC out of several songs:
- **Paste at ▶ playhead** adds the copied LRC as a new song starting at the playhead, with a yellow `♫ Title ♫` header line.
  If the playhead is inside a song you can *Insert* or *Replace* it. Overlaps offer to push later songs.
- **Shift** (the offset slider) moves only the song under the playhead and writes it into the LRC.
  **Ripple** moves the following songs too. **Undo** / Cmd+Z reverts edits.
- **Rename** (or click the song name, top-left) sets the real title shown in the header.
- **Tap Sync** retimes just the current song (stopping early keeps the untapped lines). With plain text pasted, it adds a new song at the playhead. **Save .lrc** exports the whole playlist; loading it again restores the songs.

## iPad / iPhone view
With **Remote** ticked (top-left of the plugin), click **QR** to scan the code with your iPad/iPhone camera, or open the address shown (e.g. `http://192.168.1.20:8765`)
in Safari on a device on the same Wi-Fi. Click the address in the plugin to copy it. Each plugin instance uses the next free
port (8765–8774). Tip: Share → *Add to Home Screen* gives a full-screen view. The first time, macOS may ask
whether Logic can accept incoming network connections — allow it.
Swipe (or scroll) the lyrics to browse without moving Logic; tap **Follow playhead** or press play to return.

| Scan QR code from Logic | Live teleprompter on iPhone / iPad |
| :---: | :---: |
| <img src="docs/images/plugin-qr-code.jpg" alt="QR code popup in Logic Pro" width="460" /> | <img src="docs/images/iphone-remote-view.jpg" alt="Karaoke Lyrics on iPhone Safari" width="220" /> |

Supports standard LRC, multiple timestamps per line, `[offset:]`, `[ti:]`, `[ar:]`, and enhanced word tags
(`<mm:ss.xx>word`) for word-by-word highlighting.

## License
Copyright © 2026 Rodrigo Riquelme. Released under the [GNU AGPLv3](LICENSE).
Built with [JUCE](https://juce.com), used under its AGPLv3 open-source license.
