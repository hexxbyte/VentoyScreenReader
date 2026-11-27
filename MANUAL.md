# Ventoy Boot Screen Reader: User Manual

This speaks the Ventoy boot menu, before an operating system starts, so you can
hear the names of your disk images. It is an unofficial add-on and is not part
of Ventoy.

IMPORTANT: Use a spare USB drive, and keep another way to start your computer.


## What you need

- A computer with a 64-bit Intel or AMD processor that starts in UEFI mode.
  Older BIOS (legacy) starting and ARM computers will not work.
- Secure Boot turned off. If the computer runs Windows with BitLocker, find
  your BitLocker recovery key before changing firmware settings.
- Sound hardware that works with the Intel HD Audio driver included here.
  Many computers may not. USB, Bluetooth and HDMI audio are not tested. Some
  laptops need extra driver settings, which this version does not offer.
- A USB drive that already has Ventoy on it. Get Ventoy from
  <https://www.ventoy.net> and install it first. Installing Ventoy erases the
  drive. Tested with Ventoy 1.1.18.
- A Windows computer to run the installer.


## Install

1. Download the screen reader's release zip file, not a copy of the source
   code. Extract the whole zip file to a folder on a Windows computer.
2. Plug in the Ventoy USB drive.
3. Run Install.cmd. If Windows will not give a partition a drive letter, run
   it as administrator.
4. Choose the drive by number, check its name and size, then type YES.
5. Safely eject the drive.

The installer does not format or partition anything. Do not use gdisk to make
the installation work: saving with gdisk converts a normal Ventoy drive to a
different partition style and may stop it starting.

It saves a backup in your user folder, under VentoyScreenReader-backups.


## Starting the computer

Start from the USB drive, usually through the computer's boot menu key.

If the computer has more than one sound output, each one is announced in turn,
speakers first. When you hear the one you want, press Enter. The next output
starts five seconds after the speech ends. Each output is announced once. If
you do not choose one, the first output offered is used and Ventoy starts. You
are asked every time. With only one output, there is no question.

If you hear nothing for two minutes, the driver may not work with this
computer. To get back, turn the computer off, remove the USB drive, and start
again. This works if you did not change the computer's usual boot order.


## Keys

- Control, pressed by itself: stop speaking. Some computers' firmware may not
  report this key by itself.
- Minus: quieter.
- Equals or plus: louder. There are ten levels. The start level is 7.
  The volume is not remembered after restarting.
- 9: speak more slowly.
- 0: speak faster. There are ten speeds. The start speed is 3, which is the
  voice's normal speed. Speed 1 is the slowest and speed 10 is the fastest.
  The speed is not remembered after restarting.
- All other keys work as usual in Ventoy.

Because minus, equals, plus, 9 and 0 are used by the reader, you cannot type
them on boot screens while it is running. This includes 9 and 0 on a number
pad. There is no repeat key yet.


## Things to know

- Only Ventoy's text mode can be read. The installer turns it on. If the menu
  is silent for about 20 seconds, the reader suggests pressing F7.
- Speech stops when an operating system takes over. That system or installer
  needs its own screen reader. Some images show silent graphical menus.
- The F1 Help screen is long. Control stops it. Press Escape to leave Help.
- At the message that ventoy_grub.cfg does not exist, press Enter.
- After an image fails to start, Ventoy may ignore keys for about half a
  minute before it returns to the menu.
- The voice is US English. Other languages are not read properly.
- Password prompts, file checksum screens and many boot images are not tested.


## After updating Ventoy

An update replaces the screen reader's startup file. Run Install.cmd again.


## Uninstall

Run Uninstall.cmd, choose the drive, and type YES. It restores Ventoy's startup
file and your earlier display setting.


## If installation is interrupted

Run Install.cmd or Uninstall.cmd again. If the drive does not start, use
Ventoy's official program and choose Update (not Install). Update keeps your
disk images.


## Licenses and source

This add-on's own code is under the MIT License. In the release zip, see
LICENSE.txt; the code is in the source folder. The parts below keep their own
licenses; see the LICENSES folder in the release zip.

- SVOX Pico speech engine and US English voice data: Apache License 2.0.
  Source: <https://github.com/ihuguet/picotts>
  commit 21089d223e177ba3cb7e385db8613a093dff74b5 (engine source unchanged).
- AudioDxe audio driver, unchanged prebuilt file from OpenCorePkg 1.0.8:
  <https://github.com/acidanthera/OpenCorePkg>
  It is built with EDK II (<https://github.com/tianocore/edk2>); its license is
  included as EDK2-License.txt.

Ventoy itself is not included.
