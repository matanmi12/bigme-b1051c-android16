# Known issues: InKognito 1.3

Release `InKognito-B1051CPro-v1.3-20261219` (1.1 plus display module 0.1.67 and E-Ink Control 0.16.11; on one tablet, as an update, we ran the release candidate 0.1.67-rc1 (its display library is byte-identical to 0.1.67; the final zip differs only in its module.prop text and was never installed) and E-Ink Control 0.16.11; neither was ever run from a clean install). This list will change as testers report back.

## Status of this release

- **A fresh install from zero (data wipe) of this exact build has not been re-tested; the full install path was
  last tested on 2026-11-11 (alpha 7). The update path (`update`, flashing this exact build) was not flash-tested
  either.** The changes in this release ran on the developer's tablet as app and module updates (E-Ink Control
  0.16.0 was checked there as an app update); they were not run as a flashed image. On 2026-11-11 a full install
  (with the data erase), its first start with Google setup and InKognito Setup, and `restore-stock` were run on a
  real tablet (the developer's), and the problems that run found were fixed afterwards. `update` has run on a
  real tablet with alpha 5, alpha 6, alpha 7 (not published), beta 1 and the 1.0 changes. The fix for the first
  start of a fresh install has not been confirmed on a second clean install, which is why the restart after
  setup is still asked for. The installer always backs up first; keep that backup.
- **Not yet run on a tablet:** the install without Google (Android's own setup instead of
  Google's) of this exact build, and `gapps` on a started tablet, and a tablet whose bootloader is already stuck on the hidden dm-verity warning (see "Hidden
  power-off warning" below).
- **Not tested:** a clean install of this exact build; `install --gapps`; the color tables from files with a clean install of this build. Display module 0.1.60 was checked on one tablet only, as an update from 0.1.59 (2026-12-06): both tables loaded, same look by eye. The `install --gapps` path has not been tested.
- **Existing tablets and the color tables.** Display module 0.1.60 loads the stock color tables from files that you send once
  with `python inkognito.py luts --backup <folder> --push` (INSTALL.md, section 11). Until then colors are paler
  (the stock-table step is skipped). The command needs the backup folder of your first `install`, a stock system image or the stock
  table files, adb, and one restart.
- The installer is also run end to end against a simulated tablet before every release: a disk image laid out
  like the B1051C Pro and filled from a stock 4.9.0 backup, with a stand-in for mtkclient.
- The boot image the installer builds holds the same kernel, device tree and ramdisk contents as the one on the
  developer's tablet. Only the ramdisk's gzip compression differs: Python's zlib instead of Magisk's zopfli.

## Installing

- **The first start restarts once by itself.** Boot 1 installs the InKognito layer and reboots before any
  setup screen appears. This is expected; let it run.
- **Restart once after setup (temporary).** On the alpha 6 test install, part of the display layer's
  permissions only loaded from the second start on, and until then the display ran with some operations
  blocked. This release fixes that, but the fix has not yet been confirmed on a second clean install. Until it
  is, restart the tablet once after InKognito Setup (power menu, Restart).
- **"Magisk needs an internet connection" right after the first start.** If an app or a computer asks for root
  in the first minute, before Magisk has finished its own setup, this message can appear. Close it (Cancel).
  Nothing needs to be downloaded; wait until the home screen is up before you use root.
- **After the installer's final restart the tablet may stay dark or show the charging picture.** Hold power for
  3 to 5 seconds and let go; once more if the charging picture shows (INSTALL.md, Troubleshooting).
- **USB debugging on Bigme's stock firmware** needs a helper app, because Bigme's settings hide the Build
  number (INSTALL.md, section 3).
- **mtkclient has to catch the tablet while it starts.** The installer restarts it over adb; without adb, hold
  power for about 12 seconds with the cable connected. The e-ink screen may show nothing while this happens.
- **Only over stock firmware 4.9.0.** The installer builds the InKognito boot image from your stock one; a boot
  image rooted with Magisk, or from another firmware, is refused before anything is written.
- **"Orange state" notice.** With an unlocked bootloader, the bootloader shows a notice for about 5 seconds at
  every start. The e-ink panel may not display it. This is normal.
- **Hidden power-off warning.** If the tablet ever switches itself off about 5 seconds into starting, with
  nothing on screen, that is the bootloader's dm-verity warning: the panel does not show it, and the state can
  stick after a verification failure. Workaround: switch on, and when the screen flashes, press power briefly
  about once per second for about 10 seconds (INSTALL.md, Troubleshooting).
- **e-ink during boot.** The screen can sit unchanged for a minute or more at a time while the tablet starts.
- **Going back to stock** erases your data unless your backup also holds `userdata` (INSTALL.md, section 12).

## Display and pen

- **"Hyper" refresh mode is not available.** The kernel rejects it for this panel size.
- **Anti-shake is off by default.** Turn it on from its Quick Settings tile, or per app in an E-Ink Control
  profile. It makes scrolling look smoother in Fast and Extreme, but each screen update takes longer. In Regal it
  makes no difference.
- **Pen (ink layer) mode is experimental.** InKognito draws a provisional stroke right away, and the app's own
  stroke then replaces it.

## Apps

- **Phone and Messaging are switched off.** The tablet has no SIM slot, so the dialer and the SMS app are
  disabled for the user (first install, and once on an update). Settings › Apps › See all apps brings them
  back. Contacts stays.
- **Module updates through the Magisk app are new.** The display, Launcher3 and keyboard modules carry an
  update link, so a fix can arrive without a full release; display module updates 0.1.56 and 0.1.57 are
  published that way. Install an update only when you accept it in the Magisk app.

## Keyboard

- **Swipe typing only with the Google apps added.** HeliBoard has no swipe library of its own; the one it uses
  is Google's (`libjni_latinimegoogle.so`) and is part of the MindTheGapps download that `install --gapps` /
  `gapps` fetches. Without the Google apps there is no swipe typing unless you load a library yourself in
  HeliBoard's settings.
- **No handwriting.** Install Gboard from the Play Store if you want handwriting.
- **No word suggestions in some text fields.** Fields that ask the keyboard for no suggestions get none. The
  search field in Settings is one of them. Try a normal text field before you assume a problem.
- **A language needs a dictionary** for suggestions and swipe typing. HeliBoard has English and a number of
  other languages built in, and InKognito adds a Hebrew dictionary. For a language without one, add a
  dictionary in HeliBoard's settings.
- **Android's own (AOSP) keyboard is switched off**, not removed. It can be switched back on in Settings,
  Apps.
- **After an update from alpha 6** the keyboard becomes HeliBoard only if your default keyboard was still
  Android's own.

## Google

- **Not Play Protect certified** (with the Google apps added). InKognito is based on a GSI. If Google sign-in or the Play Store complains,
  register the tablet's GSF Android ID at <https://www.google.com/android/uncertified>. You can skip sign-in
  during setup and do it later.
- The Google apps are not in the download: `install --gapps` / `gapps` downloads MindTheGapps from its official
  release page (about 490 MB; needs internet) and builds the module on your computer. If the download or its
  SHA-256 check fails, nothing is changed on the tablet and you can install without Google and add it later.
  Only the MindTheGapps core (Play services, Play Store, Google Services Framework) and the Google Setup
  Wizard are used. Install other Google or Amazon apps from the Play Store.
- **Adding Google apps after Android's setup is finished** does not show Google setup unless you pass
  `--reopen-setup`; add the account in Settings instead. The path with `gapps` on a started tablet has not yet been
  run on real hardware (only its steps against a mock); the module itself is byte-for-byte the one earlier releases
  carried.

## Security

- **USB debugging is on by default, and a computer must be allowed first.** The first time a computer
  connects, the tablet asks "Allow USB debugging?". Only allow your own computer. This is a userdebug build,
  so an allowed computer can get a root shell with `adb root`. Turn USB debugging off in Developer options
  when you do not need it (INSTALL.md, section 10).
- Root (Magisk 30.7) is included and enabled.
- **A root request while the screen is off is denied.** Magisk's question opens behind the lock screen and
  counts as "deny" after 10 seconds. Ask again with the screen on. E-Ink Control and Lock & Sleep are allowed
  root during the first start and are not affected.
- **The system is signed with public test keys.** The TrebleDroid GSI this release is built on is a userdebug
  build signed with the publicly known AOSP test keys. An app signed with those keys can be given system-level
  permissions. Install apps only from sources you trust. This is normal for GSI-based ROMs,
  but you should know it.

## Hardware

- **Fingerprint sensor: not supported.**
- **No cellular.** The B1051C Pro is a Wi-Fi-only tablet.
- **Front light:** the two channels (cold and warm) are controlled from sliders in the notification shade.
  Android's own brightness slider is replaced by them.
- **Off-mode charging** (charging while the tablet is off) shows a static picture, with no battery percentage
  or animation.

## Reporting a problem

Post in the XDA thread with the installer output, the slot letter it printed, and what the tablet showed.
Please do not post serial numbers, your GSF Android ID, Wi-Fi network names or account names.
