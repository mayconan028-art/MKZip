# Building Se7enZip 4.0

Everything builds as **one Xbox 360 project**: the app, zlib, the LZMA SDK and UnRAR. UnRAR is pulled in through a single "unity" file, so no per-file settings are needed.

## 1. What you need

| Item | Notes |
|---|---|
| Windows PC | Windows 7, 10 or 11 |
| Visual Studio 2010 Professional or higher, with SP1 | Express can't load the Xbox 360 platform |
| Xbox 360 XDK | 2.0.21256 (Sep 2013) or another late 2.0 XDK, installed after VS2010 |
| RGH/JTAG console | DashLaunch plus a launcher (Aurora, FSD or XeXMenu), and FTP or USB to copy files |

## 2. Build and run

1. Pick **Release | Xbox 360**. Debug works but decompresses several times slower.
2. Press **F7**. The output is `Release\Se7enZip.xex`.
3. Rename it to `default.xex` and copy it to any folder you like on the console (there is no required/default folder; the app's `MKZip.log` is generated next to the `.xex`, in whatever folder it is in) by FTP (Aurora/FSD: `xboxftp`/`xboxftp`, passive, 1 connection) or USB.
4. Launch it from Aurora, FSD or XeXMenu.



Note for the open xsdk build: link with
`-Wl,--wrap,xsdk_log_open -Wl,--wrap,xsdk_log_write -Wl,--wrap,xsdk_log_write_bytes -Wl,--wrap,xsdk_log_close`
so the xsdk runtime's automatic `default.log` stays off (it could otherwise
land in the HDD/USB root). The app's only log is `MKZip.log`, generated next
to the running `default.xex`, in whatever folder it is in.

## Tests on a PC (Linux)

`tests/run_tests.sh [screenshot-dir]` builds the app sources with the host
g++ against a simulated `Plat::` in a temp directory and runs the test suite
(menu contents, FATX names, accented font, listing + single-file extraction
for ZIP/TAR/TGZ/GZ/RAR and — with `SE7EN_SAMPLE_7Z=/path/file.7z` — a real
7z, raw split archives (`.zip.001`/`.002`/… for every format, missing-part
errors), copy/paste conflicts, delete, rename, and a simulated-controller
walk through the UI). The split-RAR test intercepts UnRAR's libc calls with
`-Wl,--wrap` (`tests/unrar_wrap_linux.cpp`), mirroring what the Xbox POSIX
shim (`third_party/unrar_xbox/xbox_posix.cpp`) does on the console. With a screenshot directory it also renders the screens to
PPM files. `tools/mkfont.py` regenerates `src/FontData.cpp`.
