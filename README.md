# VentoyScreenReader

An unofficial add-on that speaks the [Ventoy](https://www.ventoy.net) boot menu
before an operating system starts, so you can hear the names of your disk
images. It does not require rebuilding Ventoy. It is not part of the Ventoy
project.

Use a spare USB drive if you can, and keep another way to start your computer.

## What you need

- A 64-bit Intel or AMD computer that starts in UEFI mode
- Secure Boot turned off. If you use BitLocker, find your recovery key before
  changing firmware settings.
- Sound hardware that works with the included Intel HD Audio driver
- A USB drive with Ventoy already on it (tested with Ventoy 1.1.18).
  Installing Ventoy erases the drive.
- Windows, to run the installer

## Install

1. Download the zip file from this repository's Releases page, and extract all
   of it. The installer is not run from a copy of the source code.
2. Plug in the Ventoy USB drive.
3. Run `Install.cmd`.
4. Choose the drive by number, check its name and size, then type `YES`.
5. Safely eject the drive.

The installer does not format or partition the drive. After updating Ventoy, run
`Install.cmd` again. To remove the screen reader, run `Uninstall.cmd`.

## Keys

| Key | Action |
|---|---|
| Control, pressed by itself | Stop speaking |
| Minus | Quieter |
| Equals or plus | Louder |
| Enter, during sound output selection | Use the output just announced |

With more than one sound output, each is announced in turn, speakers first. The
next one starts five seconds after the speech ends. After three rounds with no
choice, the first one offered is used. You are asked at every start.

If you hear nothing for two minutes, turn the computer off, remove the USB
drive, and start again.

## Limits

- Only Ventoy's text mode can be read. The installer turns it on.
- Speech stops when an operating system takes over.
- US English only.
- There is no repeat key.
- Some computers may not report Control by itself.
- Some laptops need extra audio driver settings, which are not offered.
- USB, Bluetooth and HDMI audio are not tested.

The full instructions are in [package-src/README.txt](package-src/README.txt).

## How it works

A small UEFI program takes the place of Ventoy's startup file, and Ventoy's own
file is kept beside it as `BOOTORIG.EFI`. The program watches the text that
Ventoy writes to the screen, turns it into speech with SVOX Pico, plays it
through the AudioDxe driver, and then lets Ventoy run as usual.

See [BUILDING.md](BUILDING.md) to build and test it.

## Folders

| Folder | Contents |
|---|---|
| `reader` | The screen reader, packaging script and tests |
| `package-src` | Installer, uninstaller and user instructions |
| `uefi-speech` | What SVOX Pico needs to run under UEFI, and a speech test |
| `logger` | The first menu-reading prototype; the reader still uses two of its files |
| `pico-test` | Tests of SVOX Pico on Windows |
| `audio` | Early sound tests and helper scripts |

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
