# GuitarCam

Play through your VST3 plugins, over a song if you like, film yourself, and get **one MP4 with sound and picture already in
sync**. No DAW, no video editor: choose your tone and press Record.

![GuitarCam's main window: the camera on top, the song below it, and the plugins, the instrument, the monitor and the Record button at the bottom](resources/images/main-window.png)

## Features

- Live VST3 effects with low latency (ASIO). Tested with Neural DSP plugins.
- Play along with a song (MP3, WAV, AIFF, FLAC or OGG).
- Film with any camera, or with your phone over Wi-Fi, with nothing to install on it.
- `take.mp4` a few seconds after you stop, plus each track as a WAV file.
- A take survives a crash or a full disk.
- No account, no telemetry, no internet.

## Use

Windows 10/11 x64. [Download](../../releases/latest) the installer or the portable ZIP, and follow the
[guide](resources/guide/ReadMe.txt).
To build it yourself, see [CONTRIBUTING](.github/CONTRIBUTING.md).

## Privacy

GuitarCam collects no data. It has no account and no telemetry, and it does not connect to the internet: it will not send
any information to another computer unless you ask it to. The phone camera sends its video only to your own PC, over your local
network.

## Verifying downloads

Windows releases are built and tested on GitHub by the [Release workflow](.github/workflows/release.yml) from this repository.
They are not code-signed, so Windows may warn the first time you run them ("More info", then "Run anyway"). Each release lists
the SHA-256 of its files and carries a build attestation: check a download with `Get-FileHash <file>` in PowerShell, or its
origin with `gh attestation verify <file> --repo rubenconf/GuitarCam`.

## Licence

Copyright (C) 2026 Ruben. Free software under the [GNU AGPLv3](LICENSE); modified versions must keep the credit to the original
author ([NOTICE](NOTICE)). Third-party licences come with the app in its `licenses` folder. VST and ASIO are trademarks of
Steinberg Media Technologies GmbH. Neural DSP is a trademark of Neural DSP Technologies Oy; GuitarCam is not affiliated with it.
