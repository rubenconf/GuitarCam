# Contributing

## Report a problem

Open an issue and say what you did, what you expected and what happened. Two files help a lot: the newest log (Settings > Open logs)
and the `take.json` of the take. They hold the names of your devices, plugins and folders: remove what you do not want to publish.

## Propose a change

Please open an issue before you write code, so we can agree on the change first.

Contributions are accepted under the same licence as GuitarCam, the GNU AGPLv3: by opening a pull request you agree that your
change is published under it. Issues, ideas and test results are welcome too.

## Build on Windows

You need Visual Studio 2026 with the "Desktop development with C++" workload, which includes CMake and Ninja, and Git.

GuitarCam uses its own build of FFmpeg, made from FFmpeg's own code, x264 and LAME only, so that its complete source comes with every
copy. Build it once with [MSYS2](https://www.msys2.org) (UCRT64 shell, with `make diffutils mingw-w64-ucrt-x86_64-gcc
mingw-w64-ucrt-x86_64-nasm mingw-w64-ucrt-x86_64-pkgconf` installed) from the three source archives named in
`tools/build-ffmpeg-windows`, or take them from the `licenses/FFmpeg-source.zip` of any GuitarCam copy:

```bash
tools/build-ffmpeg-windows ffmpeg-0cad0744d7.tar.gz x264-0480cb05.tar.bz2 lame-3.100.tar.gz ../ffmpeg-guitarcam
```

It takes about 20 minutes (prefix `JOBS=2` on a PC with 8 GB of memory) and writes three ZIP files: the DLLs (`-lgpl-shared`),
`ffmpeg.exe` (`-gpl`) and their source (`-source`). CMake checks them against the pinned SHA-256; after a build of your own, pass
its values as `GC_FFMPEG_WIN64_SHA256`, `GC_FFMPEG_CLI_SHA256` and `GC_FFMPEG_SOURCE_SHA256`. In a **Developer PowerShell for Visual Studio**:

```powershell
$ffmpeg = "../ffmpeg-guitarcam/ffmpeg-n9.1-34-g0cad0744d7-guitarcam"
cmake --preset windows-debug "-DGC_FFMPEG_ARCHIVE=$ffmpeg-lgpl-shared.zip" "-DGC_FFMPEG_CLI_ARCHIVE=$ffmpeg-gpl.zip" `
    "-DGC_FFMPEG_SOURCE_ARCHIVE=$ffmpeg-source.zip"
cmake --build --preset windows-debug
$env:PATH = "$((Get-Item build/windows-debug/_deps/ffmpeg-*-guitarcam-gpl/bin).FullName);$env:PATH"   # ffmpeg.exe
ctest --preset windows-debug
```

The app is `build/windows-debug/src/app/GuitarCam_artefacts/Debug/GuitarCam.exe`. For the portable ZIP, configure and build the
preset `windows-release` in the same way and run `cpack --preset windows-release`; it is written to `build/package/`.
The installer needs [NSIS](https://nsis.sourceforge.io) 3: pass the path of its `makensis.exe` as `GC_MAKENSIS` when you configure,
build the target `gc_installer`, and check it with `tools/check-installer.ps1 <setup.exe> <ZIP>`.

Published versions are built on GitHub by the **Release** workflow (`.github/workflows/release.yml`), started by hand for a
version tag: it tests, packages and attests the files, and attaches them and their SHA-256 to that release.

## Build on Linux

[Nix](https://nixos.org/download) with flakes provides the compiler and every tool:

```bash
nix develop                      # the first time, this downloads the toolchain
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
build/linux-debug/src/app/GuitarCam_artefacts/Debug/GuitarCam
```

JUCE needs over 1 GB of memory per compiler process; add `--parallel 4` to the build on a small machine.

## Code

- C++23, formatted with `clang-format` 21 or later (`tools/format-check --fix`) and without compiler or `clang-tidy` warnings.
- Nothing on the audio thread may allocate, lock, wait, log or touch files.
- Follow the module rules below. The build fails if a module links something it may not.
- Functions that can fail return `gc::Expected<T>`; they do not throw.
- Every change of behaviour comes with a test. Test media is generated, never recorded or copied.
- A new dependency needs an issue first, and a licence compatible with the AGPLv3.
- Start each new source file with the two licence lines that the other files have.

On Linux, `tools/verify` runs every check: secrets, include rules, formatting, build, tests, `clang-tidy` and the sanitizers.
On Windows, build and test as above, and run `tools/check-includes` and `tools/format-check` from Git Bash. Commit messages follow
[Conventional Commits](https://www.conventionalcommits.org).

## Architecture

GuitarCam is hexagonal: the **core** holds its own logic in standard C++ and owns the interfaces ("ports") it needs; every library
lives in an **adapter** behind one of those ports; the **app** builds the adapters and hands them to the core.

### Modules

| Folder | CMake target | What it does |
|---|---|---|
| `src/core/base` | `gc_base` | Shared vocabulary: errors, log, queues between threads |
| `src/core/audio` | `gc_audio` | The real-time engine: tracks, effect chains, gains, meters, transport |
| `src/core/plugins` | `gc_plugins` | The plugin catalogue and the plugin host port |
| `src/core/video` | `gc_video` | Camera capture and preview, and the conversation with a phone that films |
| `src/core/record` | `gc_record` | Takes: writers, the sync model, the plan of the final file, recovery |
| `src/core/session` | `gc_session` | Settings and session documents |
| `src/core/application` | `gc_application` | The use cases (`AppController`) and the state the UI shows (`AppState`) |
| `src/adapters/juce/*` | `gc_juce_*` | UI, audio devices, plugin hosting, WAV files, storage, event loop |
| `src/adapters/ffmpeg/*` | `gc_ffmpeg_*` | Camera input and preview decoding, song decoding, the `ffmpeg` program |
| `src/adapters/net/phone` | `gc_net_phone` | The phone camera's page: local HTTPS server, its certificate, the code to scan |
| `src/adapters/os` | `gc_os` | Camera list, keeping the PC awake, child processes |
| `src/app` | `GuitarCam` | Creates everything and connects it |

Rules, checked when CMake configures and by `tools/check-includes`:

1. The core uses only the standard library and vetted header-only utilities. No JUCE, FFmpeg or system header, and no such type in a
   port.
2. Core modules depend only on `gc_base`. Two exceptions: `gc_plugins` uses `gc_audio`, because a plugin is an audio processor, and
   `gc_application` uses all of them, because it connects them.
3. An adapter wraps one library and does not depend on other adapters, except `gc_ffmpeg_cli`, which starts processes through `gc_os`.

### Threads

| Thread | Does | Must never |
|---|---|---|
| Main | UI, `AppController`, loading plugins and their windows; polls the engine 30 times a second | block for long |
| Audio | `AudioEngine::process`, called by the audio driver | allocate, lock, wait, log or touch files |
| Camera capture | Reads frames and stamps them on arrival | touch the UI |
| Preview | Decodes the newest frame, only when the UI has taken the last one | delay the capture |
| Stem writers, video recorder | Empty the take's queues into files | |
| Phone server | Answers the phone; only while the phone is the chosen camera | touch the UI or files |
| Backing load, plugin scan, finalize | One long job each; the scan runs in its own process. Finalize makes one take's video after another, at low priority, while the next take may record | |

Threads talk through atomics, bounded lock-free queues and immutable snapshots of the effect chain. A full queue counts what it drops,
and the UI shows it once the loss would be noticed.

### Audio block

For each block that the driver delivers, in this order:

1. Take up the recording that starts or stops here. Its first block is the take's start, to the sample.
2. Instrument: input → recorded dry → effects → gain and mute → recorded.
3. Backing track: song → effects → gain and mute → recorded.
4. Monitor: both tracks → volume → the chosen pair of outputs.

### Sync

The audio device is the only clock. While a take records, the engine reports where the device clock stood, in host time, at the start
of every block; `ClockTrack` uses those points to place each camera frame on the audio timeline, so the two do not drift apart.

The reference is what the musician heard. Counted in samples from the start of the take, each recorded stream is late by `D`:

| Stream | Delay `D` |
|---|---|
| Backing track | 0 |
| Instrument | output latency + input latency + plugin latency + manual correction |
| Instrument, dry | output latency + input latency + manual correction |
| Video | output latency + manual correction of the camera |

Finalize never cuts the video. Each audio stream is moved by the difference between the video's delay and its own: later with silence
at the start, or earlier by trimming it. `SyncModel` and `FinalizePlan` are pure functions, tested with tables of cases.

### The phone as the camera

The phone opens a page (`resources/phone/camera.html`) that GuitarCam serves over HTTPS on this PC's address in the local network.
Browsers lend the camera only to HTTPS pages, so the PC makes a certificate for itself, good for the addresses its router may give it; the key that signed it is thrown away. The
server runs only while the phone is the chosen camera, answers only to addresses of a local network, and only with the key in the
code that the player scans, which is new every time.

- **Time.** The page asks the PC for the time again and again; `PhoneClock` keeps the fastest answers and turns the phone's time into
  the PC's. Each frame carries the moment it was captured, so a slow network delays it without moving it.
- **Take.** The phone always compresses, and keeps the last two seconds. Record and Stop are moments, not signals: the phone sends from
  the last key frame before the start up to the end. Finalize trims what came before the start.
- **Quality.** The page asks for the largest picture the camera gives at 60 frames per second, then for any higher rate at that
  size; when the browser gives no 60, the largest picture stays, as the phone is held. It steps down only when the browser refuses to
  compress a size; frames the phone has no time for are counted and reported. When the network falls far behind, the bit rate goes
  down so that no frame has to be skipped.
- **Network.** Batches are numbered and repeated until they arrive. After Stop, the take waits while data keeps coming; after 20 s of
  silence it is made with what there is.
- **Without H.264** in the browser, the page sends JPEG images instead.

`PhoneSession` holds these rules in the core, without a network; `PhoneHttpServer` only translates requests.

### A take on disk

```
2026-12-24_20-05-09/
  take.mp4             the result
  instrument.wav       with the effects
  instrument_dry.wav   without them
  backing.wav          when there is a song
  take.json            what is needed to finalize the take again
```

While it records there is also `take_video.mkv`, deleted once `take.mp4` is ready. File headers are refreshed every few seconds, so
after a crash the files can still be read and finalized.

### Tests

- `tests/unit`: the core, with fakes.
- `tests/contract`: one suite per port, run against the fake and the real adapters.
- `tests/integration`: the adapters with the real libraries, up to a whole synthetic take through `ffmpeg`. `phone_end_to_end` films takes with
  a real browser; it is run by hand, because it needs Chrome or Edge.
- `tests/architecture`: the module and include rules reject violations.
