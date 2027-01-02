# Wipeout XL / 2097

This project is a rewrite of Wipeout XL / 2097 inspired by [wipeout-rewrite](https://github.com/phoboslab/wipeout-rewrite). It is based off a [decompilation](https://github.com/Yash-Singh1/wipeout-xl-decomp) of the PS1 version of Wipeout XL & 2097 and another partial decompilation of the PC release.

The goal of this project is to keep the original behavior as much as possible while also upgrading the game with more capabilities. Here is a rough list of the changes in this game compared with the original PS1 version:
- Higher resolutions (HD Mod support, accurate rendering w/out PGXP)
- Downsampling to a chosen resolution, with smoother edges from higher-resolution rendering
- Uncapped framerates (physics & game logic still limited to original framerate)
- Widescreen support
- Split-screen for one on one mode
- Loading in Wipeout and Wipeout 64 tracks (this won't be perfect but it works pretty well right now)
- Five optional [Concept circuits](tools/tracks/README.md) and support for [custom tracks](tools/tracks/README.md#make-a-track). Both are off by default. Press **~**, turn on **Files → Enable Concept tracks**, and choose **Racing Class → CONCEPT** and use left and right to switch tracks.
- [Track viewer](tools/tracks/README.md#explore-a-course-in-3d) for every single-player circuit. Press **~**, choose **Track Viewer**, pick a track from the list and click **Open in viewer** to go straight there. **F6** is a shortcut on Racing Class, during the race, in the pause menu or on the results screen. Click the track name for course details. **R** previews a lap, **Space** pauses motion and **P** turns the cursor into a live pixel magnifier in either viewer. **Enter** returns to the race, pause menu or results.
- Higher render distance (configurable if you prefer older style)
- Custom music
- Touch controls for mobile and web (WIP)
- Controller vibration: the pads shake at a hit, as the picture does, and growl with the launch thrust, so the throttle can be judged on the digital face buttons. The start's boost wants the throttle held at one precise amount (5/8 of the ship's top thrust to 6/8, and nothing above it, where the start stalls), which the original gets from an analogue throttle - the neGcon's button I, or the analogue stick - and a digital button cannot show: the growl is that feedback. Its strength is a slider in the debug console
- Autosave & converting save files
- Minor culling & depth buffer fixes

If you would like to change any of the settings or files for the game press the <kbd>`</kbd> or <kbd>~</kbd> key on your keyboard to toggle the debug UI. It has multiple tabs with many options to configure.

Choose a rendering **Resolution** in the debug UI, then a target under **Downsample to**.
Targets are multiples of PS1 native resolution: 1× is 320×240 for NTSC, 2× is 640×480, and so on.
PAL uses 256 lines; widescreen adds columns. Rendering at 4× and downsampling to 2× gives smoother
edges at 640×480. Targets above the rendering resolution use the rendering resolution. Off is the default.

**Downsampling style** has two choices:

- **Box** averages the whole picture, including the HUD, and enlarges it with sharp pixels.
  Targets divide the rendering scale exactly, so 4× to 1×, 8× to 2× and 16× to 4× all work.
  A saved target that no longer divides an automatic rendering scale uses the nearest lower divisor.
  Scales count pixels along each axis: 2× to 1× averages four source pixels per output pixel.
- **Adaptive** smooths enlarged flat pixels while preserving fine detail at the rendering resolution.
  The target sets the coarse pixel grid, rather than forcing the whole picture to that resolution.
  It detects detail from the image, so it cannot always distinguish 2D from 3D.

The adaptive approach is inspired by [DuckStation](https://github.com/stenzek/duckstation), with independently
written shaders. See [the attribution](licenses/THIRD_PARTY.md#adaptive-downsampling).

The settings file stores the target as `downsample` and the style as `downsample_style`, with 0 for Box
and 1 for Adaptive. `WIPEOUT_DOWNSAMPLE=2` selects a 2× target for one run; `WIPEOUT_DOWNSAMPLE_STYLE=1`
selects Adaptive. A target of zero disables either style. Existing settings with `downsample = 1` still
target PS1 native, using Box unless a style is chosen.

## Getting Started

To play this game, you will need a copy of Wipeout XL or Wipeout 2097. Store it somewhere on your computer.

If you are on Windows (x64 or Arm) or macOS (Apple Silicon or Intel, macOS 11 or later), you can download the latest build from the Releases and select your .cue file or archive of your PS1 rom when the app or exe prompts you for your game files. Users on all other platforms will have to [build](#build) the launcher themselves.

On Linux (x86-64) and the Steam Deck, download the `.AppImage`, make it executable (`chmod +x`, or the file's properties) and open it. It needs an OpenGL 3.3 driver and glibc 2.28 or later (Debian 10, Ubuntu 18.10, Fedora 29 or anything newer). On a Steam Deck, open it once in Desktop Mode to choose your game files, then add it to Steam as a non-Steam game.

## SLOP LINE - Everything below this line is autogenerated

The PlayStation game (USA, SCUS-94351) running natively on macOS, Linux and
Windows, and in a web browser. One code base builds all four (the same game, the
same platform layer over SDL3 and OpenGL; the web uses WebGL 2). The game is the console's own code: the decompiled C of the retail
executable, compiled for the PC, with the PlayStation libraries replaced by the
platform layer (OpenGL drawing at any resolution, the sound chip, the CD drive,
pads and memory cards). [The lockstep test](tools/trace/lockstep.sh) compares
the port's drawing with a recording of the PlayStation game.

## What you need

- Your copy of the PlayStation disc (Wipeout XL USA, or WipEout 2097 Europe):
  a `.cue` with its `.bin` or WAV tracks, a `.bin` without its `.cue`, a
  `.chd`, or an archive of an image (`.7z`, `.zip`, `.rar`, `.tar`, `.gz` and the like). Older copies
  with the data track packed with ECM (`.bin.ecm`) and the music tracks in
  Monkey's Audio (`.ape`) work too, in an archive or as they are (choose the
  `.ecm`). A version 5 CD CHD is converted once to a raw bin/cue pair in the
  user's data folder, like ECM. CD ZLIB, LZMA and FLAC, and the general ZLIB,
  LZMA and Huffman codecs work; parent-dependent images, older CHD versions
  and non-CD images do not. The music plays from the disc's audio tracks,
  the intro and ending movies from its movie files.
- Or the Sega Saturn's disc (Wipeout XL Japan, or WipEout 2097 Europe), in
  the same forms. The game is the PlayStation's, made from the Saturn's data:
  its tracks, scenery, ships, HUD, menus' art, font, sounds, music (Cold
  Storage's Saturn soundtrack) and movies. What the Saturn has nothing for is
  drawn here (the PlayStation pad's button icons, a few small textures).
- To build: CMake, Ninja, a C compiler (Clang or GCC), libcurl on Linux, and SDL3 3.2 or later
  (zlib for the test traces is optional). Where CMake does not find SDL3 it
  downloads and builds it (`-DWIPEOUT_BUILD_SDL=ON` always does). The same
  goes for libarchive (`libarchive-dev` on Linux, Homebrew's `libarchive` on
  macOS; `-DWIPEOUT_BUILD_LIBARCHIVE=ON` always builds it).

## Build

Each build has its own folder under `build/`. macOS uses Homebrew's `sdl3` and `jpeg-turbo`:

```sh
cmake -S . -B build/mac -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build/mac
```

It also makes `build/mac/Wipeout XL.app`, with the Mac version's icon and the
Homebrew libraries it uses inside (copy it to `/Applications`).

The recorder uses the static libjpeg-turbo library when its CMake package is available.
It preserves quality 95 and full 4:4:4 chroma. Minimal builds can use the slower portable
encoder with `-DWIPEOUT_FAST_JPEG=OFF`; release builds require the SIMD codec.
This software is based in part on the work of the Independent JPEG Group.
See [JPEG notices](licenses/libjpeg-turbo.txt).


Linux (for example Debian 13 or Ubuntu 25.04: `libsdl3-dev libgl-dev
libcurl4-openssl-dev`): the same two commands with `build/linux`.
`cmake --install build/linux --component wipeoutxl` also installs the menu entry
and icon. libcurl is only loaded for the update check, if the system has it.

The disc is chosen with the desktop's file dialog, through its portal or
Zenity; without either, start the game with `--disc`.

Windows, with MSYS2's MinGW-w64 (UCRT64 or CLANG64 shell, packages `cmake`
`ninja` `gcc` or `clang`): the same two commands with `build/windows`. From
macOS or Linux, with the MinGW-w64 cross compiler, use the toolchain file:

```sh
cmake -S . -B build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake
ninja -C build/windows
```

`wipeoutxl.exe` is a single file, with SDL3 and the C runtime linked in and the
PC version's icon.

Windows on Arm, from macOS or Linux with
[llvm-mingw](https://github.com/mstorsjo/llvm-mingw):

```sh
cmake -S . -B build/windows-arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-aarch64.cmake -DLLVM_MINGW=/path/to/llvm-mingw
ninja -C build/windows-arm64
```

The release's downloads (a universal `Wipeout XL.app` for Apple Silicon and
Intel Macs, the x64 and Arm Windows programs, and the x86-64 Linux AppImage), from a Mac, into
`build/release-assets/`:

```sh
tools/release.py --version 0.0.4 --llvm-mingw /path/to/llvm-mingw \
                 --smoke-disc "path/to/Wipeout XL (USA).cue"
```

Each is self-contained: SDL3, libarchive and its compression libraries are
built into it from source rather than taken from Homebrew.

GitHub Actions (`.github/workflows/ci.yml`) runs the tests on Linux and macOS and builds
all of these, the web page and the phone apps on every push; a run's page keeps its
macOS, Windows and Linux builds for 14 days. For a release, push its tag (`v0.0.10`): once
everything passes, the four downloads are in a draft release, to add notes to and publish.

The AppImage is built in Docker (`tools/linux/Dockerfile`, AlmaLinux 8), so
`tools/release.py --only linux-x64` works on Linux too; `--only linux-arm64`
makes one for Arm. It holds the program, its icon and licences; OpenGL, the C
library, and the X11, Wayland and sound libraries are the player's own.
Without FUSE, start it with `--appimage-extract-and-run`.

The web, with Emscripten:

```sh
emcmake cmake -S . -B build/web -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DWIPEOUT_WEB_DISC="path/to/Wipeout XL (USA).cue"
ninja -C build/web
```

The web build bounds function inlining to avoid excessive compiler memory use
in older iOS WebKit. Keep those web-specific compiler/linker options together;
removing only the LLVM or Binaryen bound can recreate large Asyncify functions.
`wipeoutxl.html.symbols` maps function indices for profiling.

This makes `wipeoutxl.html`, `wipeoutxl.js` and `wipeoutxl.wasm`, and, as
wipeout-rewrite's web build has its data beside the page, the disc the page
loads by itself: `WIPEOUT_WEB_DISC` (your own copy) links the `.cue` and its
`.bin` tracks into `build/web/disc/` and writes `wipeoutxl-data.json`, which
names it. Put `build/web` on any web server with the links followed
(`cp -RL build/web site`), or try it with `python3 -m http.server` in
`build/web` and open `http://localhost:8000/wipeoutxl.html`. A host can also
put a disc there by hand: `disc/Wipeout XL (USA).cue` with its tracks is found
without a `wipeoutxl-data.json`, and the JSON (`{ "disc": "url/of/the.cue" }`)
can point anywhere on the site. With `-DWIPEOUT_WEB_DISC_MUSIC=OFF` only the
data track goes into `disc/` (about 86 MB in place of about 700): the game
plays, without its music.

For a muted phone test over your LAN, run `python3 tools/serve_web.py --host YOUR_LAN_IP`
from the repository root and open `http://YOUR_LAN_IP:8768/phone.html`. It keeps 3x
widescreen rendering, enables touch controls and the FPS counter, and serves only
the data track. Small compressed chunks use the HTTP cache even on a plain HTTP
LAN address. The first preparation creates a compressed cache under `build/phone-cache`.
This helper requires a CUE with separate data and music files. The normal web page
and full-music build remain available as above.

Add `--music` to publish `phone-music.html` alongside the muted test. It includes
every original CD track and enables audio. Tap **Play with sound** after the disc loads. This starts audio inside a user
gesture before the game opens its audio device. If the browser interrupts audio,
the **Enable sound** button resumes it. On iOS, the mixed audio plays through a
media element started by the same gesture. Music streams through a shared six MiB decoded cache with small
track headers. The server must remain reachable for uncached music chunks.
The mixer schedules short Web Audio buffers ahead of playback, with a bounded
queue, so rendering does not have to meet a main-thread audio callback deadline.
Uncached music sectors load in the background while sound effects continue;
music resumes from the same sample once its data is ready.
If browser save storage does not respond within five seconds, Play becomes
available with a notice that the session will not save changes. Existing browser
saves remain untouched. Normal save restoration and autosaving continue when
storage is available.

For static hosting, run `python3 tools/serve_web.py --music --export build/web-static`
and upload the contents of `build/web-static/`. Its `index.html` enables streamed
music; `phone.html` is the muted version. These are ordinary HTML, JS, WASM, CUE
and binary chunk files. They need no API, Python process, service worker or custom
compression headers, and relative URLs allow hosting under a subdirectory.

For local phone crash checks, `phone-music-check.html` uses the same music build
and saves a small diagnostic snapshot once per second to `build/phone-diagnostics/`.
It includes audio activation and media state, scheduled audio queue and underruns,
FPS, heap capacity, music fetch state, graphics API timings, GPU fence waits and WebGL context loss. The static
export excludes this diagnostic hook.

The mobile web page has a **Full screen** button. Browsers with the Fullscreen API
enter full screen directly. On iPhone with iOS 16, open the page in Safari, use
**Share > Add to Home Screen**, and launch Wipeout XL from that icon to remove the
browser bars. The game resizes on rotation and keeps its HUD and touch controls
clear of the notch and home indicator. This does not require a service worker;
the game still needs access to the server for files missing from the HTTP cache.

## Phones and tablets (iOS, Android)

The same game runs on iPhone, iPad and Android, landscape and full screen (OpenGL ES 3), with touch controls
(below) and widescreen on from the start. SDL3 and libarchive are downloaded and built into the app.

iOS (Xcode; the simulator needs no signing):

```sh
cmake -S . -B build/ios -G Ninja -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphonesimulator \
      -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build/ios wipeoutxl
codesign --force --sign - "build/ios/Wipeout XL.app"
xcrun simctl install booted "build/ios/Wipeout XL.app"
```

For a device, configure with `-G Xcode -DCMAKE_SYSTEM_NAME=iOS -DWIPEOUT_IOS_TEAM=<your team id>
-DWIPEOUT_IOS_BUNDLE_ID=<an id of yours>`, open the project in Xcode and run it on the device (the first
configure takes a while: Xcode checks every one of libarchive's tests). Put the disc image (the `.cue` with its
`.bin` files, or a `.zip`/`.7z` of them) in the Files app, On My iPhone (or iPad) > Wipeout XL; the game finds
it there, or says where to put it.

Android (the Android SDK with NDK 28 and Gradle 8 with JDK 17 or 21; `platform/android`):

```sh
cd platform/android
gradle assembleDebug        # app/build/outputs/apk/debug/app-debug.apk
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

At the first start the game looks for the disc image in its folder on the device's storage
(`Android/data/com.example.wipeoutxl/files`, reached from a computer over USB, or `adb push`); without one
it asks, and "Choose files..." picks the `.cue` with its `.bin` files (or a `.zip`/`.7z`) with the system's
picker and copies them in. On both, the debug console (the button at the top left) changes the disc later; the
new one is used from the next start. The two-player link modes need the second player's copy of the game,
which only the desktop programs hold: on a phone they find no partner, as on the web.

## Debug console

Press **~** (below Esc) to open the debug console. Press **Esc** or **~** to close it.
Pick a page from the sidebar or use the top-left menu in a narrow window.
**Hold to preview** reveals the game until you release the button.

- **Performance** shows display and game frame rates, a frame-time graph and the FPS overlay switch.
- **Track Viewer** loads the track you choose straight into the viewer.
- **Recorder** is off by default. Choose **Last 3 seconds** to freeze and resume with **Tab**, or
  **Manual recording** to start and stop with **Tab** while the game runs. Capture up to 240 FPS,
  including interpolated frames. Step with `,` and `.`, zoom with **−** and **+**, and click a
  pixel to inspect the primitives that drew it. Middle-click to clear the selection.
  **Record every session** saves your inputs and timing for [tools/replay.sh](tools/replay.sh)
  from the next launch on.
- **Graphics**, **Game**, **Controls** and **Audio** cover rendering, startup,
  controllers, touch input and sound. Hover over a setting label for more detail.
- **Saves** manages memory cards and imports. **Files** selects discs, optional tracks and folders.

Changes are saved to `wipeoutxl.ini` in the user's data folder. Restart the game after changing
the saves folder or enabling Concept tracks. Dear ImGui (`platform/third_party/imgui`, MIT) draws the console.
Its headings use `assets/fonts/lettering.ttf`, an outline font redrawn from the game's letters by
`tools/gen_lettering.py`.

## Settings and saves

`wipeoutxl.ini`, the memory cards (`memcard0.mcr`), the unpacked discs (`discs/`), the recordings (`replays/`,
`frames/`) and on Windows the log (`wipeoutxl.log`) are kept in the user's data folder:

- Windows: `%APPDATA%\Psygnosis\WipeoutXL`
- macOS: `~/Library/Application Support/Psygnosis/WipeoutXL`
- Linux: `~/.local/share/Psygnosis/WipeoutXL`

When that folder cannot be had or written (AppData moved to a drive that is gone, for example), the game uses the
first of these it can write: on Windows the program's own folder, then `%LOCALAPPDATA%\Psygnosis\WipeoutXL`; on every
system `WipeoutXL` in the home folder. The console's Files page and the log say which folder is in use and why. Disc
and other paths inside such a folder are written from there, so it can be moved. The choice is in
`platform/folder.c`.

**Portable mode:** put an empty text file named `portable.txt` beside the program (`wipeoutxl.exe`, `Wipeout XL.app`
or the `.AppImage`). All of the files above are then kept in that folder, and it can be moved to another drive or
computer. Keep the disc image in it too: paths inside the folder are stored from there. The first portable start has
fresh settings and saves; to keep yours, copy `wipeoutxl.ini` and the `memcard` files from the usual folder. If the
folder cannot be written, the game says so and uses the usual one. On a Mac, first move the downloaded app with the
Finder: until then macOS may run it from a hidden copy, which does not see the file.

To move only the unpacked discs, set **Unpacked discs** in the console's Files page (`disc_dir`).

## Credits

[Third-party notices](licenses/THIRD_PARTY.md) include the Monkey's Audio decoder license and DuckStation attribution.
