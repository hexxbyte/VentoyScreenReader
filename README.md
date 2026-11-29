# Ventoy Screen Reader

An unofficial add-on that speaks the [Ventoy](https://www.ventoy.net) boot menu before an operating system starts. It does not require rebuilding Ventoy and is not part of the Ventoy project.

This file is for developers. To install and use the screen reader, see the [user manual](doc/readme.md).

## How It Works

A small UEFI program takes the place of Ventoy's startup file, while Ventoy's original file is kept alongside it as `BOOTORIG.EFI`.

The program monitors the text Ventoy writes to the screen, converts it to speech using SVOX Pico, plays the audio through the AudioDxe driver, and then lets Ventoy continue running normally.

## Repository Structure

| Folder | Contents |
|---|---|
| `doc` | The user manual |
| `reader` | The screen reader, packaging script, and tests |
| `package-src` | Installer, uninstaller, and release license text |
| `uefi-speech` | Components needed to run SVOX Pico under UEFI, plus a speech test |
| `logger` | The original menu-reading prototype; the reader still uses two of its files |
| `pico-test` | Tests for SVOX Pico on Windows |
| `audio` | Early audio tests and helper scripts |

## Building a Release

These instructions are for Windows. Run all commands from the repository's root directory.

```
build.cmd
```

This downloads the speech engine, audio driver, and license files, builds the reader, and places the release ZIP and its SHA-256 checksum in `release/`.

An existing ZIP in that folder is replaced. This command does not run tests or publish anything.

### Building and Running Tests

To build the release and run all tests:

```
build.cmd -Test
```

This requires QEMU, which is not downloaded automatically. See [Tools](#tools) for information about where the build scripts look for it.

The test build also downloads Ventoy and Alpine Linux. After building, it runs the test scripts listed under [Tests](#tests), including the initial step that builds the Windows version of Pico.

Tests can take a while to complete. A failing test does not prevent the remaining tests from running.

The ZIP and SHA-256 checksum in `release/` are updated only if every test passes. Otherwise, the existing release files are left untouched, and the newly built ZIP is placed in `dist/`.

### Manual Selection Format

If `pandoc.exe` is available in a directory on your `PATH`, the user manual is included in the ZIP as `readme.html`. Otherwise, it is included as `readme.md`.

Pandoc is not downloaded, and the build script does not search for it outside `PATH`. If Pandoc is found but the conversion fails, the build stops.

### Build Requirements

LLVM and Python must already be installed. The build script does not download either one and checks for both before downloading anything.

- LLVM
- Python 3.8 or newer, available on `PATH`

See [Tools](#tools) for information about where the build scripts look for LLVM.

Downloaded files are verified against fixed SHA-256 checksums and stored in `downloads/`.

An existing `pico-src/` directory is reused. The build script checks for the presence of key files but does not verify the entire source tree.

The remaining sections cover requirements for testing and building manually.

## Tools

The following tools are required:

- LLVM
- Python 3
- QEMU (for virtual machine tests)

LLVM and QEMU do not need to be on `PATH`. The scripts search for each tool in this order:

1. The directory specified by the `LLVM_DIR` or `QEMU_DIR` environment variable.
2. Directories listed in `PATH`.
3. Common installation directories, such as `C:\Program Files\LLVM` and `C:\Program Files\qemu`.

If a tool is installed elsewhere, set the corresponding environment variable.

For example, to specify a custom QEMU installation directory in PowerShell for the current session:

```
$env:QEMU_DIR = 'D:\Tools\qemu'
```

## External Files

The following files are not included in the repository.

The `build.cmd` script downloads all of them except the Ventoy and Alpine Linux test files, which are downloaded when using `-Test`.

If building manually, download the files and place them in the specified directories.

| File | Required location |
|---|---|
| [picotts](https://github.com/ihuguet/picotts), commit `21089d223e177ba3cb7e385db8613a093dff74b5` | `pico-src/` |
| OpenCorePkg 1.0.8 release ZIP, extracted from the [releases page](https://github.com/acidanthera/OpenCorePkg/releases) | `opencore-release/extracted/`, containing `X64/EFI/OC/Drivers/AudioDxe.efi` |
| OpenCorePkg's `LICENSE.txt` | `opencore-release/LICENSE.txt` |
| [EDK II](https://github.com/tianocore/edk2)'s `License.txt` | `opencore-release/EDK2-License.txt` |
| Ventoy 1.1.18 Windows ZIP, extracted from the [releases page](https://github.com/ventoy/Ventoy/releases) (required for VM tests and the installer test) | `ventoy-release/extracted/`, containing `ventoy-1.1.18/` |
| `alpine-virt-3.24.4-x86_64.iso` from [Alpine Linux](https://alpinelinux.org/downloads/) (required only for `test_boot.py`) | `alpine-release/` |

## Building Manually

Run:

```
python reader/build_package.py
```

You can run this command from either the repository root or the `reader/` directory.

Before running it, download and place the required files as described in [External Files](#external-files). Ventoy and Alpine Linux are not required for this build.

The script builds the reader without running tests and writes the resulting ZIP to `dist/`. It replaces the previous package contents in that directory.

Note: Two builds from the same source may not produce byte-for-byte identical ZIP files.

## Tests

The `build.cmd -Test` command runs all the tests described below.

To run the tests individually, first build the Windows version of Pico:

```
python pico-test/test_pico.py
```

Then, run the remaining tests from the `reader/` directory.

| Script | What it checks | Requirements |
|---|---|---|
| `test_installer.py` | Installer and uninstaller using folders | Built package, Ventoy |
| `test_release.py` | The packaged reader | Built package, Ventoy, QEMU |
| `test_controls_vm.py keys cards` | Stop, volume, and speed keys; audio output selection | Ventoy, QEMU |
| `test_boot.py` | Booting Alpine Linux | Ventoy, QEMU, Alpine Linux ISO |
| `test_textmode.py` | Switching to text mode | Ventoy, QEMU |
| `test_long.py` | Long menu entries and rapid key presses | Ventoy, QEMU |
| `test_reader.py`, followed by `compare.py` | Speech output compared with the Windows build | Ventoy, QEMU |
| `test_menus.py` | Scrolling, submenus, and messages | Ventoy, QEMU |

### Test Safety

The tests use virtual machines and ordinary files. They do not write to physical drives.

The installer test does not cover USB drive detection or drive-letter assignment.

## License

This project's own code is licensed under the [MIT License](LICENSE).

The release ZIP also contains third-party components, each distributed under its respective license. Copies of these licenses are included in the ZIP's `LICENSES/` directory.

- [SVOX Pico](https://github.com/ihuguet/picotts) engine and US English voice: Apache License 2.0.
- AudioDxe from [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) 1.0.8: BSD 3-Clause License. It is built using [EDK II](https://github.com/tianocore/edk2), which is licensed under BSD-2-Clause-Patent.

The third-party source code and files are not included in this repository. Ventoy is not included either.