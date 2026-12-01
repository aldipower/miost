# MioST

A GEM configurator for the iConnectivity mioXL, mioXM and mioXC, for the Atari ST/STe.
It talks to the device over plain DIN MIDI using the protocol in
`spec/Common+System+Exclusive+Commands+TNG.pdf` (rev. 1b15). The interface is in
English or German.

## Wiring

Connect the Atari's MIDI OUT to a DIN IN on the mio, and the DIN OUT of the **same
port pair** back to the Atari's MIDI IN. That port must not filter SysEx. MioST
warns before any change that would cut its own connection, such as switching off
that port's input or output, filtering SysEx on it, or making the port inactive.

## What it does

- **Ports tab:** all MIDI ports by type, name, in/out state, active filters and
  remaps, and status: hosted USB device, RTP session partner, or which port is
  the Atari's own. Activity LEDs come from the device's port monitor.
  - Double-click a port (or press Return) for its settings.
  - When a port is selected, clicking its ✓ in the In or Out column switches that side on or off.
- **Routing tab:** a matrix with inputs as rows and outputs as columns.
  - Click a cell to toggle a route; drag to paint several.
  - Hovering a cell shows both port names in the info line.
  - The *Swap* button in the top-left corner shows the outputs as rows instead,
    so they get full names too.
- **Filters & remaps tab:** every active filter and remap, in the style of
  `mioctl filter` / `mioctl remap`. Double-click a line to edit it.
- **Port dialog:**
  - Names, port active, input/output on, running status.
  - System and channel filters for input and output (click a row or column header to toggle a whole row or column).
  - Channel remaps for input and output.
  - RTP-MIDI session settings for network ports; preset/scene selector settings for control ports.
- **Device menu:**
  - Device info and device name; presets (load, save, rename); save preset; revert.
  - Network settings: DHCP or static IP, and the number of RTP sessions.
  - USB host reservations (reserve or release a device on a port), USB device MIDI port count.
  - Reset settings (SetGroup).
  - Restart, factory reset, restart into bootloader, switch off.
- **File menu:** backup to and restore from `.SYX` files (BulkRequest / BulkTransfer with
  handshaking). The file holds the raw device messages.
- **Demo mode:** a simulated mioXL. It is offered when no device answers, or via File > Demo mode.

Changes apply in the device at once but are only kept after *Save preset*. The info line
shows `(modified)` until then. If a change needs a device restart (IP mode, port counts),
MioST offers to save and restart, then reconnects by itself.

Keyboard: ^K connect, ^B backup, ^Q quit, ^I info, ^P presets, ^S save,
^N network, ^U USB host, ^R reload, ^1/^2/^3 or Tab for the tabs, arrows to
scroll or select, Return to open a port, Help for about. In dialogs, Esc or Undo cancels.

Settings (language, inactive ports, activity LEDs, live updates) are kept in
`MIOST.INF` next to the program.

## Getting it onto a floppy

`MIOST.ST` is a 720 KB double-density disk image (FAT12, 80 tracks, 2 sides,
9 sectors per track) holding `MIOST.PRG`. Keep the disk writable, otherwise
MioST cannot store `MIOST.INF`.

- **Real floppy from Linux:** put a 3.5" DD disk into the drive and write the
  image sector by sector. This replaces everything on the disk.

      dd if=MIOST.ST of=/dev/fd0 bs=512 conv=fsync

  `/dev/fd0` is the internal floppy drive. A USB floppy drive shows up as
  `/dev/sdX` instead, and not every USB drive can write 720 KB disks.
- **Gotek with FlashFloppy:** copy `MIOST.ST` onto the USB stick and select it
  on the drive.
- **Without the image:** `MIOST.PRG` is a single file. Copying it onto any disk
  or partition the ST can read works just as well.

## Running in Hatari

Put `MIOST.PRG` into a directory, use it as the GEMDOS hard disk and start the program:

    hatari --machine ste --monitor mono -d DIR --auto 'C:\MIOST.PRG'

With no device on MIDI it offers *Demo*. To test the real MIDI path without a
device, run the simulator behind Hatari's MIDI port:

    make tools/simbridge
    : > to.mid; : > from.mid
    tools/simbridge to.mid from.mid &
    hatari ... --midi-in to.mid --midi-out from.mid

Hatari's fast-forward mode makes emulated time run faster than the bridge can
answer, so use real-time speed for this test.

## Building

Needs `m68k-atari-mint-gcc` with gemlib, and libcmini (`LIBCMINI=...`, default
`~/.local/opt/libcmini-0.54`).

    make                       # MIOST.PRG
    make disk                  # MIOST.ST floppy image with MIOST.PRG
    make test HOSTCC=cc        # protocol, client and simulator tests on the host

The texts live in `tools/strings.txt` (UTF-8, `KEY @@ English @@ German`).
`tools/mklang.py` regenerates `src/lang.c`/`src/lang.h` with the Atari character set.

Source overview:

| File | Content |
|---|---|
| `src/proto.c` | message builder/parser, 7-bit encodings |
| `src/mio.c` | device model and protocol client (portable, tested on the host) |
| `src/sim.c` | simulated mioXL (device side of the whole spec) |
| `src/atari.c` | MIDI transport (Iorec buffer 16 KB), timer, files |
| `src/ui.c` | GEM dialog toolkit |
| `src/main.c`, `src/dlg.c` | window, menus, dialogs |

## Notes on the protocol

These points come from checking the spec against
[mioctl](https://codeberg.org/pmatilai/mioctl), which was reverse-engineered from Auracle traffic:

- **Errors in the spec examples:** some message lengths are wrong (GetParmVal generic 0x10 should be 13; HardwareInfo
  GetParmVal 0x0E should be 15), two NumParmValBlock counts are wrong, the AMP example contains 0x80, and the
  RetCmdDef table disagrees with its example. MioST computes all lengths
  itself, and it reads RetCmdDef both ways.
- **Filters and remaps need the feature flags:** they only work when the matching bits in PortFeatureFlags are
  set. MioST sets and clears these bits itself and leaves the AMP bit alone.
- **Two things only real hardware can confirm:**
  - whether the mio accepts configuration on a DIN port (the spec allows it);
  - the order of Note Off/Note On in filters and remaps. The spec says bit 0 / sub-ID 1 is Note Off; mioctl
    has them the other way round. MioST follows the spec. To check, block only Note Off and see what passes.
- **mioctl bugs MioST avoids:** `--dynamic` sets the static IP mode; static IPs whose first byte is below 16
  are encoded in 4 instead of 5 bytes; device commands are sent with data class 0x01.

## Not included

- AMP (Advanced MIDI Processor) is planned as phase 2.
- The free user-data fields are not editable.
- Scenes beyond selecting the active scene are missing, because spec section 5.3.2 is not written yet.
- Firmware updates: the mio only takes firmware over its USB port in bootloader mode, and the ST has no USB.
- The demo device's port counts are an approximation of a mioXL. With a real device everything is read from it.
