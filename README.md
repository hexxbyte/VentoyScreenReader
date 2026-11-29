# Ventoy Screen Reader

An unofficial add-on that speaks the [Ventoy](https://www.ventoy.net) boot menu
before an operating system starts. It does not require rebuilding Ventoy. It is
not part of the Ventoy project.

**This file is for developers.** To install and use the screen reader, read the
[user manual](doc/readme.md).

## How it works

A small UEFI program takes the place of Ventoy's startup file, and Ventoy's own
file is kept beside it as `BOOTORIG.EFI`. The program watches the text that
Ventoy writes to the screen, turns it into speech with SVOX Pico, plays it
through the AudioDxe driver, and then lets Ventoy run as usual.

## Folders

| Folder | Contents |
|---|---|
| `doc` | The user manual |
| `reader` | The screen reader, packaging script and tests |
| `package-src` | Installer, uninstaller and the license text for the release |
| `uefi-speech` | What SVOX Pico needs to run under UEFI, and a speech test |
| `logger` | The first menu-reading prototype; the reader still uses two of its files |
| `pico-test` | Tests of SVOX Pico on Windows |
| `audio` | Early sound tests and helper scripts |

## Make a release

These steps are for Windows. Run the commands from the top folder of this
repository.

```
.\build.cmd
```

This downloads the speech engine, audio driver and license files, builds the
reader, and puts the zip and its SHA-256 file in `release/`. It replaces an
earlier zip there. It does not run tests or publish anything.

To also run the tests:

```
.\build.cmd -Test
```

This needs QEMU, which is not downloaded. See [Tools](#tools) for where it is
looked for. It also downloads Ventoy and Alpine Linux. After building, it runs
the test scripts listed under [Tests](#tests), including the first step that
builds the Windows copy of Pico. They take a while. A failed script does not
stop the others. The zip and SHA-256 file in `release/` are only written if all
of them pass; otherwise they are left as they were, and the new zip is in
`dist/`.

If `pandoc.exe` is in a folder on your PATH, the user manual goes in the zip as
`readme.html`. Otherwise the zip has `readme.md`. Pandoc is not downloaded, and
is not looked for anywhere else. If it is found but the conversion fails, the
build stops.

LLVM and Python must already be installed; the script does not download them. It
stops with an error, before downloading anything, if it cannot find one. See
[Tools](#tools) for where it looks for LLVM. Python 3.8 or newer must be on your
PATH.

Downloads are checked against fixed SHA-256 values and kept in `downloads/`.
An existing `pico-src/` folder is reused; only the presence of key files in it
is checked.

Everything below is only needed for testing, or for building by hand.

## Tools

- LLVM
- Python 3
- For virtual machine tests, QEMU

LLVM and QEMU do not need to be on your PATH. The scripts look for each one in
this order:

1. The folder named by the `LLVM_DIR` or `QEMU_DIR` environment variable
2. Your PATH
3. The usual install folders, such as `C:\Program Files\LLVM` and
   `C:\Program Files\qemu`

If you installed one somewhere else, set its variable. For example, in
PowerShell, for the current window:

```powershell
$env:QEMU_DIR = 'D:\Tools\qemu'
```

## Files to download

These are not included in the repository. `build.cmd` gets all but the last two,
and with `-Test` it gets those too. If you build by hand, put them in these
places.

| What | Where |
|---|---|
| [picotts](https://github.com/ihuguet/picotts), commit `21089d223e177ba3cb7e385db8613a093dff74b5` | `pico-src/` |
| The OpenCorePkg 1.0.8 release zip, extracted ([releases](https://github.com/acidanthera/OpenCorePkg/releases)) | `opencore-release/extracted/`, so that `X64/EFI/OC/Drivers/AudioDxe.efi` is inside it |
| OpenCorePkg's `LICENSE.txt` | `opencore-release/LICENSE.txt` |
| [EDK II](https://github.com/tianocore/edk2)'s `License.txt` | `opencore-release/EDK2-License.txt` |
| For virtual machine tests and the installer test: the Ventoy 1.1.18 Windows zip, extracted ([releases](https://github.com/ventoy/Ventoy/releases)) | `ventoy-release/extracted/`, which then contains `ventoy-1.1.18` |
| For `test_boot.py` only: `alpine-virt-3.24.4-x86_64.iso` from [Alpine Linux](https://alpinelinux.org/downloads/) | `alpine-release/` |

## Build by hand

```
python reader/build_package.py
```

Run it from the top folder or from `reader`, after downloading the files above
(Ventoy and Alpine are not needed for this). It builds the reader without
running tests, and writes the zip to `dist/`. This replaces the earlier
contents of the package folder in `dist/`.

Two builds of the same source may not be byte-for-byte identical.

## Tests

`.\build.cmd -Test` runs all of these. To run them one at a time, first build the Windows copy of Pico, which several tests compare against:

```
python pico-test/test_pico.py
```

Then, from the `reader` folder:

| Script | What it checks | Needs |
|---|---|---|
| `test_installer.py` | Installer and uninstaller, using folders | Built package, Ventoy |
| `test_release.py` | The packaged reader | Built package, Ventoy, QEMU |
| `test_controls_vm.py keys cards` | Stop, volume and speed keys, sound output selection | Ventoy, QEMU |
| `test_boot.py` | Starting Alpine Linux | Ventoy, QEMU, Alpine image |
| `test_textmode.py` | Switching to text mode | Ventoy, QEMU |
| `test_long.py` | Long names and rapid key presses | Ventoy, QEMU |
| `test_reader.py`, then `compare.py` | Speech compared with the Windows build | Ventoy, QEMU |
| `test_menus.py` | Scrolling, submenus and messages | Ventoy, QEMU |

The tests use virtual machines and ordinary files. They do not write to physical
drives. The installer test does not cover finding a USB drive or assigning drive
letters.

## License

This project's own code is under the [MIT License](LICENSE).

The release zip also contains third-party parts, which keep their own licenses
(copies are in its `LICENSES` folder):

- [SVOX Pico](https://github.com/ihuguet/picotts) engine and US English voice:
  Apache License 2.0
- AudioDxe from [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) 1.0.8:
  BSD 3-Clause. It is built with [EDK II](https://github.com/tianocore/edk2),
  BSD-2-Clause-Patent.

Their source code and files are not included in this repository. Ventoy is not
included.
