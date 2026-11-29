# Ventoy Screen Reader: User Manual

The Ventoy Screen Reader speaks the Ventoy boot menu before an operating system starts, allowing you to hear the names of your disk images.

It is an unofficial add-on and is not part of the Ventoy project.

Important: Use a spare USB drive, and make sure you have another way to start your computer.

## What You Need

- A compatible computer: A computer with a 64-bit Intel or AMD processor that boots in UEFI mode. Legacy BIOS and ARM computers are not supported.
- Secure Boot disabled: Secure Boot must be turned off. If your computer runs Windows with BitLocker enabled, make sure you have your BitLocker recovery key before changing firmware settings.
- Compatible audio hardware: Sound hardware supported by the Intel HD Audio driver included with the screen reader. Many computers may not be compatible. USB, Bluetooth, and HDMI audio are not supported. Some laptops require additional driver settings that this version does not provide.
- A Ventoy USB drive: Install [Ventoy](https://www.ventoy.net) on a USB drive before installing the screen reader. Installing Ventoy erases the drive. The screen reader has been tested with Ventoy 1.1.18.
- A Windows computer: Required to run the installer.

## Installation

1. Download the screen reader's release ZIP file.
2. Extract the entire ZIP file to a folder on a Windows computer.
3. Connect your Ventoy USB drive.
4. Run `Install.cmd`. If Windows cannot assign a drive letter to one of the partitions, run the installer as administrator.
5. Select the USB drive by number. Carefully check its name and size before proceeding.
6. Type `YES` to confirm the installation.
7. Safely eject the USB drive.

Important: The installer does not format or repartition your USB drive. Do not use `gdisk` to make the installation work. Saving changes with `gdisk` may prevent it from booting.

The installer saves a backup in your Windows user folder, under `Ventoy Screen Reader backups`.

## Starting Your Computer

Boot from the USB drive, usually by opening your computer's boot menu using its boot menu key.

### Selecting an Audio Output

If your computer has multiple sound outputs, the screen reader announces each available output in turn, starting with the speakers.

When you hear the output you want to use, press Enter to select it.

- The next output is announced five seconds after the previous announcement finishes.
- Each output is announced only once.
- If you do not make a selection, the first available output is used and Ventoy starts automatically.
- You are asked to select an output each time you start the computer.
- If only one output is available, no selection is necessary.

### If You Hear Nothing

If you hear nothing for two minutes, the audio driver may not be compatible with your computer.

## Keyboard Controls

| Key | Action |
|---|---|
| `Control` (pressed by itself) | Stops speech. Some computers' firmware may not report this key when pressed by itself. |
| `-` (Minus) | Decreases volume. |
| `=` or `+` | Increases volume. |
| `9` | Decreases speech speed. |
| `0` | Increases speech speed. |
| All other keys | Work normally in Ventoy. |

### Volume

There are ten volume levels. The default level is 7.

Volume settings are not saved after restarting the computer.

### Speech Speed

There are ten speed levels:

- Level 1: Slowest.
- Level 3: Default, the voice's normal speed.
- Level 10: Fastest.

Speech speed settings are not saved after restarting the computer.

Note: The Minus, Equals, Plus, 9, and 0 keys are reserved for the screen reader. You cannot use them to type on boot screens while the reader is running. This also applies to 9 and 0 on the numeric keypad.

There is currently no key-repeat functionality.

## Things to Know

- Text mode only: The screen reader can read only Ventoy's text mode. The installer enables it automatically. If the menu remains silent for about 20 seconds, the reader suggests pressing `F7`.
- Speech ends when an operating system starts: Once an operating system takes over, the screen reader stops working. The operating system or installer must provide its own screen reader. Some disk images display graphical menus that cannot be read.
- F1 Help screen: The Help screen contains a long announcement. Press `Control` to stop speaking and `Escape` to leave the Help screen.
- Missing configuration file: If Ventoy displays a message saying that `ventoy_grub.cfg` does not exist, press `Enter` to continue.
- Failed boot attempts: After an image fails to start, Ventoy may temporarily ignore keyboard input for approximately 30 seconds before returning to the menu.
- Language: The voice uses US English. Other languages are not read correctly.

## After Updating Ventoy

Updating Ventoy replaces the screen reader's startup file.

After updating Ventoy, run `Install.cmd` again to reinstall the screen reader.

## Uninstalling

1. Run `Uninstall.cmd`.
2. Select the USB drive.
3. Type `YES` to confirm.

The uninstaller restores Ventoy's original startup file and your previous display setting.

## If Installation Is Interrupted

If installation or uninstallation is interrupted, run `Install.cmd` or `Uninstall.cmd` again.

If the USB drive no longer boots, use Ventoy's official program and select Update, not Install.

Updating Ventoy preserves your existing disk images.

## Licenses and Source Code

This project's own code is licensed under the MIT License.

In the release ZIP:

- `LICENSE.txt` contains this project's license.
- The source folder contains this project's code.
- The `LICENSES/` folder contains the licenses for third-party components.

Third-party components retain their respective licenses:

- SVOX Pico speech engine and US English voice data: Apache License 2.0.  
  Source: [picotts](https://github.com/ihuguet/picotts), commit `21089d223e177ba3cb7e385db8613a093dff74b5`. The engine source is unchanged.

- AudioDxe audio driver: Unmodified prebuilt file from [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) 1.0.8. It is built using [EDK II](https://github.com/tianocore/edk2). The corresponding license is included in the release ZIP as `EDK2-License.txt`.

Ventoy itself is not included.