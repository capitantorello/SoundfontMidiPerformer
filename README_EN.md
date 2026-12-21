# SoundfontMidiPerformer

A 16-track multitimbral GM expander for Windows 7 SP1 and later, designed for live use: 16 scenes per registration, integrated/detachable sheet music, playlists, MIDI and keyboard control, and transactional import/export to a single `.scenepack` file.

English translation of [README.md](README.md).

A pet project by Concetto Andrea Mezzatesta , camezzatesta@gmail.com

## Download

- **64-bit version** – [SoundfontMidiPerformer.exe](https://github.com/capitantorello/SoundfontMidiPerformer/releases/latest/download/SoundfontMidiPerformer.exe) (about 362 MB)
- **32-bit version** – [SoundfontMidiPerformer_x86.exe](https://github.com/capitantorello/SoundfontMidiPerformer/releases/latest/download/SoundfontMidiPerformer_x86.exe) (about 351 MB)

These are self-extracting single-file executables: neither Qt nor any dependency needs to be installed. The bundles are published as **GitHub Releases** assets (not versioned in the repository).

## Distribution

`dist/SoundfontMidiPerformer.exe` (64-bit, copy of `build/Release/SoundfontMidiPerformer.exe`) and `dist/SoundfontMidiPerformer_x86.exe` (32-bit, copy of `build/win32/Release/SoundfontMidiPerformer.exe`) are **single-file executables**: they contain the application, all DLLs (Qt, FluidSynth, RtAudio, RtMidi, zlib) and five GM SoundFonts of different sizes. No Qt or dependency installation is required. On startup they extract their files to `%LOCALAPPDATA%\SoundfontMidiPerformer\App_x64` and `App_x86` respectively, only when the contents have changed, so both versions can coexist on the same machine; user data and settings remain shared in `%APPDATA%\SoundfontMidiPerformer\library.json`. Each bundle is about 350–362 MB: it includes banks for low, medium, high, very high and extremely high RAM.

The five SoundFonts in `assets/soundfonts/` are tracked with **Git LFS**, which is needed because they exceed GitHub's 100 MB per-file limit. After `git clone`, install Git LFS and run `git lfs pull`: without LFS you only get pointer files of about 130 bytes. The bundles in `dist/` are ignored by Git and published as GitHub Releases assets.

For the live keyboard player scenario with a master keyboard, an inexpensive PC and a limited budget, see [`docs/LIVE_GUIDE.md`](docs/LIVE_GUIDE.md).

## Features

- FluidSynth engine (standard GM) with RtAudio for output and RtMidi for MIDI input.
- Configurable maximum polyphony in **Settings → Audio** (16–256 voices, default 128): changes take effect immediately, without restarting audio, and are saved in `library.json`.
- 16 tracks with receive channel (OMNI or 1–16), GM program (name shown in the PRG column), bank, volume, pan, reverb/chorus sends and inclusive left/right split points (columns **DA**/**A** in the grid).
- Global (**Settings → Global transpose**) and per-track (**TRS** column) transpose in semitones: they are added together, each with a −24..+24 range. Split and NOTE bindings keep using the raw incoming note; `Note Off` always releases the note that was actually played.
- Per-track reception of **sustain (CC 64)**, **modulation (CC 1)** and **pitch bend** can be enabled independently using the **SUS**, **MOD** and **PB** columns in the **Tracks** grid and is enabled by default. Disabling one returns the GM channel to rest (sustain/modulation to 0, bend centred).
- Per-track **HOLD** column, like the Hold function of an arranger keyboard's lower/left-hand part: notes/chords keep sounding after you release them and are replaced by the next chord. The `Hold track 1..16` actions can be bound to CC or keys; the flag is saved in the scene and in `.scenepack` files.
- 16 scenes per registration, with global effects per scene. Older 10-scene configurations are upgraded automatically: scenes 11–16 start from their defaults. Files with 32 scenes keep the first 16; bindings for scenes 17–32 are removed.
- **Song → Create song from MIDI file**: from an SMF or Karaoke file (`.mid`, `.midi`, `.smf`, `.kar`) and a maximum scene count (1–16) it creates a new registration with a single generated TXT score containing only the song lyrics and chords (chords aligned on the line above the matching lyric words, no headings or blank padding; chords inferred from note events when absent; karaoke lyrics, including those inside `.mid` files, are joined into readable lines) and scenes built from the song structure: explicit markers when available, otherwise heuristics based on chord changes, note density, silences and program changes. Extra sections are merged in order down to the requested limit. The MIDI file is not sequenced or played back: the app stays an expander.
- PDF, TXT or image sheet music attached to a song, with MIDI/keyboard page turning, zoom and a detachable/full-screen window. The current page is stored per song: switching scene does not change it.
- Configurable playlists with navigation, looping, double-click song selection and song reordering with the **▲**/**▼** buttons in the sidebar.
- Configurable bindings for CC, notes, program changes and computer keyboard keys: with `Type = KEY` you pick the key from a readable list (with Ctrl/Alt/Shift) or learn it by pressing it. MIDI learn and conflict detection included.
- Automatic saving to `%APPDATA%\SoundfontMidiPerformer\library.json`.
- Transactional export/import of songs, playlists, sheet music and (optionally) SoundFonts to `.scenepack`, with SHA-256 checksums and a mandatory preview.

## Build requirements

- Windows 7 SP1 or later (to run); build verified with Visual Studio 2019 Build Tools (v142).
- CMake 3.16+ and PowerShell 5+ (to create the bundle payload).
- Qt 5.15.2 LTS `msvc2019_64` for x64 or `msvc2019` for Win32, both with `qtwebengine` (which also provides the QtPdf DLLs; the QtPdf headers are included in `third_party/QtPdf`).
- vcpkg with the `x64-windows-v142` and `x86-windows-v142` triplets included in `cmake/triplets`.

```powershell
py -m aqt install-qt windows desktop 5.15.2 win64_msvc2019_64 -m qtwebengine --outputdir C:\Qt
git clone --depth 1 https://github.com/microsoft/vcpkg.git C:\tools\vcpkg
C:\tools\vcpkg\bootstrap-vcpkg.bat -disableMetrics
C:\tools\vcpkg\vcpkg.exe install "fluidsynth[sndfile]:x64-windows-v142" rtaudio:x64-windows-v142 rtmidi:x64-windows-v142 zlib:x64-windows-v142 --overlay-triplets=D:\progetti_vscode\sintetizzatore\cmake\triplets --triplet x64-windows-v142 --recurse
```

FluidSynth's `sndfile` feature is required to read the compressed `.sf3` SoundFont included in the bundle. RtAudio is built with only the essential features, and the `audio_apis` test verifies that WASAPI is available.

## Configuration and build

```powershell
& 'C:\Program Files\CMake\bin\cmake.exe' -S . -B build -G 'Visual Studio 16 2019' -A x64 `
  "-DCMAKE_TOOLCHAIN_FILE=C:\tools\vcpkg\scripts\buildsystems\vcpkg.cmake" `
  "-DVCPKG_TARGET_TRIPLET=x64-windows-v142" `
  "-DCMAKE_PREFIX_PATH=C:\Qt\5.15.2\msvc2019_64"
& 'C:\Program Files\CMake\bin\cmake.exe' --build build --config Release
```

For the 32-bit version:

```powershell
py -m aqt install-qt windows desktop 5.15.2 win32_msvc2019 -m qtwebengine --outputdir C:\Qt
C:\tools\vcpkg\vcpkg.exe install "fluidsynth[sndfile]:x86-windows-v142" rtaudio:x86-windows-v142 rtmidi:x86-windows-v142 zlib:x86-windows-v142 --overlay-triplets=D:\progetti_vscode\sintetizzatore\cmake\triplets --triplet x86-windows-v142 --recurse
& 'C:\Program Files\CMake\bin\cmake.exe' -S . -B build/win32 -G 'Visual Studio 16 2019' -A Win32 `
  "-DCMAKE_TOOLCHAIN_FILE=C:\tools\vcpkg\scripts\buildsystems\vcpkg.cmake" `
  "-DVCPKG_TARGET_TRIPLET=x86-windows-v142" `
  "-DCMAKE_PREFIX_PATH=C:\Qt\5.15.2\msvc2019"
& 'C:\Program Files\CMake\bin\cmake.exe' --build build/win32 --config Release
```

Core tests:

```powershell
& 'C:\Program Files\CMake\bin\cmake.exe' --build build --config Release --target test_core
.\build\tests\Release\test_core.exe
```

## Default controls

| Action | MIDI | Keyboard |
| --- | --- | --- |
| Scenes 1–16, direct selection | CC 20–31 / 33–36 | F1–F12, Ctrl+F1–F4 |
| Scene next / previous | CC 81 / CC 80 | — |
| Registration next / previous | CC 82 / CC 83 | Ctrl+PgDn / Ctrl+PgUp |
| Page next / previous | CC 84 / CC 85 | PgDn / PgUp |
| Playlist next / previous | CC 86 / CC 87 | Ctrl+Alt+PgDn / Ctrl+Alt+PgUp |
| Panic (all notes off) | CC 120 | Esc |

The mappings can be edited in the **Controls** tab. The direct-selection CCs deliberately avoid reserved GM controllers, in particular CC 32 (bank LSB) and CC 64 (sustain pedal), which remain available to the synth.

## Notes

- Included SoundFonts, selectable in **Settings → SoundFont** according to available RAM (only the active one is loaded):
  - **TimGM6mb** SF2, 5.7 MB — GPL-2.0, `assets/TimGM6mb_COPYRIGHT.txt` and `assets/GPL-2.0.txt`;
  - **FluidR3 SF3**, 20 MB — MIT, `assets/FluidR3-LICENSE.txt` (default);
  - **MuseScore General SF3**, 40 MB — MIT, `assets/MuseScore_General_LICENSE.md`;
  - **FluidR3 GM SF2**, 148 MB — MIT, `assets/FluidR3-LICENSE.txt`;
  - **MuseScore General HQ SF3**, 82 MB on disk (about 470 MB of RAM once loaded) — MIT, `assets/MuseScore_General_LICENSE.md`, for more powerful computers.
- Additional SoundFonts (`.sf2`/`.sf3`) can be added from the **Settings** tab. The SoundFont is global: it is not assigned to individual tracks, so changing it does not alter the GM banks of the scenes.
- The sample rate chosen in **Settings** is applied to the audio engine; SoundFonts are reloaded automatically if needed.
- **Note On/Off**: `Note On` with velocity 0 and running status are handled as `Note Off`; release reaches only the tracks that actually started the note, even after split/channel/track-state changes, and bindings with "consume" cannot leave hanging notes. Panic, scene changes and audio device changes silence residual voices. MIDI learn uses a separate queue, so it works even while audio is active.
- **WASAPI audio**: in **Settings → Audio** you choose the output device, sample rate (44.1 / 48 kHz) and buffer (64–512 frames). The backend is always WASAPI, no external driver is required and the configuration becomes active after **Apply audio**. If no devices are available the app remains usable and lets you rescan the list.
- Latency depends on the device and buffer: 48 kHz with 128 frames is the recommended starting point.
- The maximum polyphony (16–256 voices, default 128) is changed in **Settings → Audio** and applied immediately, without restarting the stream: lowering it to 64 or 32 reduces CPU load on less powerful PCs.
- Global and per-track transpose (−24..+24 semitones) are added together and applied to new notes; notes already started keep their previous pitch until release. Global transpose is an app preference and is not included in the `.scenepack`; per-track transpose is part of the scene snapshot.
- Per-track sustain/modulation/pitch-bend filters affect only the synth: global bindings and MIDI learn still see every incoming message. The flags are saved in the scene snapshot and travel in the `.scenepack`.
- Windows 7 requires the VC++ 2015–2019 x64 redistributable (including UCRT).
- QtPdf in Qt 5.15 is a technology preview: rendering complex PDFs may have limitations.

## License

Copyright (C) 2026 SoundfontMidiPerformer contributors.

The SoundfontMidiPerformer code is distributed under **GNU GPLv3** (`LICENSE`; in the bundle as `licenses/SoundfontMidiPerformer-GPLv3.txt`). The bundle includes the corresponding source in `source/SoundfontMidiPerformer-src.zip` and the `licenses/SOURCES-NOTICE.txt` notice.

Dependencies (used unmodified): Qt 5.15.2 LGPLv3, FluidSynth and libsndfile LGPL-2.1-or-later, RtAudio 6.0.1 MIT, RtMidi MIT, zlib. The included SoundFonts keep their own licenses, documented above and in the files under `assets/`; TimGM6mb is GPL-2.0, the others are MIT.

The only audio backend is WASAPI and requires no additional driver.

## Regenerating the icon

`resources/soundfontmidiperformer.ico` (a multi-resolution piano keyboard) is generated by `tools/MakeIcon.ps1`:

```powershell
powershell -ExecutionPolicy Bypass -File tools\MakeIcon.ps1
```
