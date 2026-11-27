# Building and testing

These steps are for Windows. Run the commands from the top folder of this
repository.

## Make a release

```
.\build.cmd
```

This downloads the speech engine, audio driver and license files, builds the
reader, and puts the zip and its SHA-256 file in `release/`. It replaces an
earlier zip there. It does not run tests or publish anything.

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

These are not included in the repository. Put them in these places.

| What | Where |
|---|---|
| [picotts](https://github.com/ihuguet/picotts), commit `21089d223e177ba3cb7e385db8613a093dff74b5` | `pico-src/` |
| The OpenCorePkg 1.0.8 release zip, extracted ([releases](https://github.com/acidanthera/OpenCorePkg/releases)) | `opencore-release/extracted/`, so that `X64/EFI/OC/Drivers/AudioDxe.efi` is inside it |
| OpenCorePkg's `LICENSE.txt` | `opencore-release/LICENSE.txt` |
| [EDK II](https://github.com/tianocore/edk2)'s `License.txt` | `opencore-release/EDK2-License.txt` |
| The Ventoy 1.1.18 Windows zip, extracted ([releases](https://github.com/ventoy/Ventoy/releases)) | `ventoy-release/extracted/`, which then contains `ventoy-1.1.18` |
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

First build the Windows copy of Pico, which several tests compare against:

```
python pico-test/test_pico.py
```

Then, from the `reader` folder:

| Script | What it checks | Needs |
|---|---|---|
| `test_installer.py` | Installer and uninstaller, using folders | Built package |
| `test_release.py` | The packaged reader | Built package, QEMU |
| `test_controls_vm.py keys cards` | Stop and volume keys, sound output selection | QEMU |
| `test_boot.py` | Starting Alpine Linux | QEMU, Alpine image |
| `test_textmode.py` | Switching to text mode | QEMU |
| `test_long.py` | Long names and rapid key presses | QEMU |
| `test_reader.py`, then `compare.py` | Speech compared with the Windows build | QEMU |
| `test_menus.py` | Scrolling, submenus and messages | QEMU |

The tests use virtual machines and ordinary files. They do not write to physical
drives. The installer test does not cover finding a USB drive or assigning drive
letters.
