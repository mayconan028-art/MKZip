# MKZip

**File manager and archive extractor for Xbox 360 RGH**, with an Aurora-style interface.
Made by **Maycon Antonio** — Instagram [@mayc028](https://instagram.com/mayc028).

> **Note:** to browse and copy files from your phone over USB, you also need the
> [MKUSB](https://github.com/mayconan028-art/MKUSB) plugin. MKZip shows the phone in its
> **Phone** tab (LB/RB) and MKUSB does the talking with the phone.
> To run more plugins than the 5 DashLaunch slots allow, see
> [MKLoader](https://github.com/mayconan028-art/MKLoader).

## Features

- Browse the internal HDD, USB drives and the game disc, Aurora-style, with LB/RB tabs
- Extract ZIP, 7z, RAR, TAR, TGZ and GZ, including split archives (`.001`, `.002`, ...)
  and password-protected ZIP/RAR; test archives without extracting
- Copy, cut, paste, rename, delete, create folders and text files
- **Multi-select with X**: mark files one by one and copy/cut/delete/send them all at once
- Elapsed time and MB/s shown on screen during copies and extractions, with total time at the end
- Run `.xex` files and GOD games, built-in MP3 player and text editor (with `.bak` backup)
- **Phone tab** (with [MKUSB](https://github.com/mayconan028-art/MKUSB)): copy files
  phone -> Xbox and Xbox -> phone over a USB cable, no root needed on the phone
- `MKZip.log` is generated only in the folder where MKZip itself is (next to its
  `default.xex`, wherever you put it): one light line per operation — copy, move,
  delete, extract, test, phone copy/send — with result, time and MB/s

## Install

There is no required/default folder: put MKZip in any folder you like (internal
HDD or USB) and launch it from Aurora (or your dashboard of choice). The
`Apps/MKZip` folder in the release package is just how the zip is organized —
move or rename it freely. Its `MKZip.log` is generated next to the `default.xex`,
in whatever folder the app is in — never in a fixed folder, the folder you are
browsing, or the drive root.

For the Phone tab, also install the [MKUSB](https://github.com/mayconan028-art/MKUSB)
plugin and follow its README. One honest exception to "no default folder": the
mailbox MKZip and the resident MKUSB plugin use to talk to each other stays at
`Hdd:\Apps\MKZip\dados\`, because the plugin (loaded by DashLaunch) cannot know
where you put MKZip, so both sides agree on that fixed address just to
communicate. That does not require MKZip itself to live there; the `dados`
folder is created only so the Phone tab can work.

## Safety

- Back up your `launch.ini` before installing any plugin, and keep a recovery USB
  drive handy (see the [MKLoader](https://github.com/mayconan028-art/MKLoader) package).
- Never load the same plugin twice (once in `launch.ini` and once through MKLoader).
- Add resident plugins one at a time and test after each one.

## Source code and license

This repository contains the full source code corresponding to the released MKZip binary.
MKZip evolved from **Se7enZip** and is licensed under the **GNU GPL v3** — see [LICENSE](LICENSE).
Third-party components (zlib, LZMA SDK, UnRAR, minimp3, Inter typeface) keep their own
licenses; see [third_party/THIRD_PARTY.md](third_party/THIRD_PARTY.md).

Build notes are in [BUILDING.md](BUILDING.md). Host tests run on Linux with
`tests/run_tests.sh`.

## Credits

Made by **Maycon Antonio** — Instagram [@mayc028](https://instagram.com/mayc028).

MKZip evolved from **Se7enZip**, licensed under the **GNU GPL v3** (full text in
[LICENSE](LICENSE)). Open-source components used:

- zlib 1.3.1 (zlib license) — Jean-loup Gailly and Mark Adler
- LZMA SDK / 7-Zip (public domain) — Igor Pavlov
- UnRAR 6.24 (UnRAR license) — Alexander Roshal. UnRAR source code may not be
  used to develop RAR (WinRAR) compatible archiver and to re-create RAR
  compression algorithm, which is proprietary. Distribution of modified UnRAR
  source code in separate form or as a part of other software is permitted,
  provided that full text of this paragraph, starting from "UnRAR source code"
  words, is included in license, or in documentation if license is not
  available, and in source code comments of resulting package.
- minimp3 (CC0-1.0) — lieff
- Inter typeface 4.x (SIL Open Font License 1.1)

Built with xsdk (xenosworks), an open homebrew SDK under the MIT license, with
no Microsoft material. The [MKUSB](https://github.com/mayconan028-art/MKUSB)
phone plugin was written from scratch for this project, studying the
architecture of xbox360-bluetooth (BT360), hiddriver360, usb-audio-x360 and
AnyLink360, and libmtp as a reading reference for the MTP protocol; no code
from those projects was copied.
