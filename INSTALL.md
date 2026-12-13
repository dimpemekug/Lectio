# Installing Lectio, step by step

This guide starts from a **stock Kindle that has never been jailbroken** and ends with Lectio running on it. It also covers updating Lectio and going back to Amazon's software.

> **Read the whole guide, and the [Risks](README.md#risks), once before you start.** Step 7 overwrites the Kindle's system partition. The backup in step 4 is your only way back, so do not skip it and do not lose it. Lectio has been tested on one unit only. Go slowly, and stop at any step that does not behave as described.

**You need:**
- A non-touch Kindle 4 (2011, silver), with the 5-way pad and no keyboard, charged above 50%. The Kindle 5th generation (2012, black) is not tested with Lectio (see step 1)
- A USB cable
- A Windows 10/11 PC (Linux works too; skip the WSL parts)
- About 3 GB of free disk space, and 1–2 hours

---

## 1. Check your Kindle

On the Kindle: **Home → Menu → Settings → Menu → Device Info**.

- **Serial number** should start with `B00E` (Kindle 4, silver, 2011). Lectio is installed and used every day on one Kindle 4 (firmware 4.1.3), and that is the only unit it has run on. A serial starting with `9023` is a Kindle 5th gen (black, 2012): minios was written for it and reports the same disk layout and keys, but Lectio has **not** been tested on one, so you would be the first. Either way, the layout check in step 4.4 stops you if yours differs.
- **Firmware version** must be **4.1.x**. If it says 4.0.x, update to 4.1.4 first, using Amazon's "Kindle (5th Generation) Software Update".

Write the serial number down. You may need it for the root password in step 3.

## 2. Jailbreak

The jailbreak only installs a developer key, so the Kindle accepts the USBNetwork package in step 3. Full instructions and the download are on the MobileRead wiki: <https://wiki.mobileread.com/wiki/Kindle4NTHacking#Jailbreak>, which links to the jailbreak thread <https://www.mobileread.com/forums/showthread.php?t=191158>.

1. Download the Kindle 4 jailbreak zip from that thread and unzip it on the PC.
2. Plug the Kindle into the PC. It appears as a drive named **Kindle**.
3. Copy **`data.tar.gz`**, **`ENABLE_DIAGS`** and the **`diagnostic_logs`** folder from the zip to the **root** of the Kindle drive.
4. Eject the drive in Windows and unplug the cable.
5. Restart the Kindle: **Menu → Settings → Menu → Restart**. It starts in *diagnostics mode* (a text menu).
6. With the 5-way pad, select **D) Exit, Reboot or Disable Diags**, then **R) Reboot System**, then **Q) To continue**. When the screen asks for **FW Left**, press **left** on the 5-way.
7. Wait about 20 s. The jailbreak screen appears, then the Kindle restarts normally.
8. **Check:** your library now contains a book called **"You are Jailbroken"**.

If the Kindle stays in diagnostics mode, first run any single test from the diagnostics menu (this writes `diagnostic_logs/device_info.xml`), then exit again as in step 6.

## 3. Install USBNetwork (SSH over the USB cable)

1. Download **`kindle-usbnetwork-0.57.N-k4.zip`** from <https://www.mobileread.com/forums/showthread.php?t=88004> (in the attached files list). Unzip it and read its `README_FIRST.txt`.
2. Plug the Kindle in and copy the **`Update_usbnetwork_*_k4_install.bin`** file from the zip to the root of the Kindle drive. Eject and unplug.
3. On the Kindle: **Home → Menu → Settings → Menu → Update Your Kindle**, then confirm. It installs and restarts.
4. Turn USBNetwork on. On the Home screen, press the **Keyboard** key to open the search box, then type each line and press Enter after it:
   ```
   ;debugOn
   ~usbNetwork
   ;debugOff
   ```
   From now on, while USBNetwork is on, the cable is a network link instead of a USB drive. Typing `~usbNetwork` again (after `;debugOn`) switches it back to drive mode. Restarting the Kindle also switches it back.
5. **Windows network setup.** Plug the cable in. Windows finds a new network adapter (*RNDIS* / *USB Ethernet*).
   - If Device Manager lists it with a warning sign, right-click it and choose **Update driver → Browse my computer → Let me pick → Network adapters → Microsoft → Remote NDIS Compatible Device**.
   - Then go to **Control Panel → Network and Internet → Network Connections**, right-click the new adapter, and open **Properties → Internet Protocol Version 4**. Set the IP address to **`192.168.15.201`** and the subnet mask to **`255.255.255.0`**, and leave the gateway empty.
6. **Log in.** In PowerShell: `ssh root@192.168.15.244`.
   - If it asks for a password, it is the Kindle's root password, which is derived from the serial number. Get it from KindleTool (`kindletool info <serial>`) or the calculator linked on the MobileRead wiki page above. If the Kindle was ever restored from a debricking image, try `mario`.
   - To log in without a password, put your public key in `usbnet/etc/authorized_keys` on the Kindle drive (see the USBNetwork README).
   - You should get a `[root@kindle root]#` prompt. Type `exit` to leave.

## 4. Install WSL and make the full backup

The build and the backup both run in Ubuntu under WSL2.

1. Open PowerShell **as administrator**, run `wsl --install -d Ubuntu`, and reboot if asked. Open **Ubuntu** from the Start menu and create a user.
2. In Ubuntu, get Lectio and its tools. `make toolchain` asks for your password and downloads about 100 MB.
   ```sh
   sudo apt-get update && sudo apt-get install -y git make
   git clone https://github.com/dimpemekug/Lectio.git ~/Lectio
   cd ~/Lectio
   make toolchain            # zig, genext2fs, e2fsprogs, zip
   make third_party/busybox  # a busybox for the Kindle (the stock one lacks tools)
   ```
3. Turn the Kindle back into **drive mode** (step 3.4, or just restart it), plug it in, and create a folder **`lectio-flash`** on the Kindle drive. From Ubuntu, copy the helpers into it. Here `D:` is the Kindle drive's letter: change `/mnt/d` to match.
   ```sh
   cp third_party/busybox scripts/discover.sh /mnt/d/lectio-flash/
   ```
   Eject, unplug, turn **USBNetwork on** again (step 3.4), and plug the cable back in.
4. **Check that Lectio knows your Kindle's disk layout.** In Ubuntu:
   ```sh
   K=root@192.168.15.244
   ssh $K sh /mnt/us/lectio-flash/discover.sh
   ssh $K "grep -e '^uImage at' -e mmcblk0p /mnt/us/lectio-facts.txt"
   ```
   You should see `uImage at 266240 …`, `uImage at 14946304 …`, and partitions **`mmcblk0p1` = 358400** and **`mmcblk0p2` = 65536** (sizes in KiB). These are the values in `scripts/layout.env`. **If any of them differ, stop here** and open an issue with your `lectio-facts.txt`. Remove the `Serial` line from it before posting.
5. **Back up the whole eMMC.** This takes 5–15 minutes and produces a ~2 GB file:
   ```sh
   mkdir -p ~/kindle-backup && cd ~/kindle-backup
   ssh $K "dd if=/dev/mmcblk0 bs=1M" > kindle-full.img
   ssh $K "/mnt/us/lectio-flash/busybox sha256sum /dev/mmcblk0"
   sha256sum kindle-full.img
   ```
   **The two hashes must be identical.** If they are not, run the `dd` line again.
6. Copy `kindle-full.img` somewhere outside WSL as well, for example a USB stick or cloud storage: `cp kindle-full.img /mnt/c/Users/<you>/Documents/`. **This file is your only way back to Amazon's software.**

## 5. Build Lectio

Build Lectio from the `main` branch you cloned in step 4, or from a release tag (`v1.0` is the first). minios's own tags (`v1.0-bare` … `v1.3-chess`) are in the minios repository, not here.

```sh
cd ~/Lectio
git checkout main && git pull
make test                        # unit tests (tests/README.md)
make test-all                    # unit, performance and end-to-end tests in the simulator
make release BACKUP=~/kindle-backup/kindle-full.img
```

The first build takes a while because it compiles MuPDF. The result is the folder **`dist/lectio/`**, which contains `rootfs.img`, `Lectio`, `busybox`, `flash.sh`, `layout.env`, `SHA256SUMS` and these docs. The same folder is also zipped as `dist/lectio-release.zip`.

Optional: run `make host`, put a few books in `~/Lectio/us/books/`, and run `build/lectio-host`. Type `d`, `s`, `e`, `n`, `h`, `q` + Enter and look at `screen.pgm` to see the screen without a Kindle.

## 6. Copy the release to the Kindle

1. Put the Kindle in **drive mode** (restart it), then plug it in.
2. Copy the release over the helpers from step 4.3 (`D:` = the Kindle drive):
   ```sh
   cp -r ~/Lectio/dist/lectio/. /mnt/d/lectio-flash/
   ```
3. Copy some books: make a folder **`books`** on the Kindle drive and put EPUB, MOBI, FB2, TXT or PDF files in it. Lectio finds books anywhere on the drive, up to four folders deep, so `books` is only a tidy place for them.
4. Eject, unplug, and turn **USBNetwork on** (step 3.4).

## 7. Install

```sh
ssh root@192.168.15.244
sh /mnt/us/lectio-flash/flash.sh install
```

`flash.sh` checks the release checksums, the partition size and the kernel position, then asks you to type **`FLASH`**. It then:
- writes `rootfs.img` to the system partition and reads it back to compare,
- wipes the diagnostics system (no longer needed: Lectio keeps Amazon's kernel and bootloader),
- reboots.

If it stops with an error, nothing has been half-written without telling you. Read the message. A `READ-BACK MISMATCH` means: **do not reboot**, and ask for help.

## 8. First start and daily use

The Kindle starts on **Home**: the book you are reading in a large tile, then Continue reading, Library, Folders, Games and Settings. The first start shows *Preparing covers…*; Back leaves the rest for later.

- **Adding books:** plug into any PC. The Kindle shows that USB is connected and appears as a drive. Copy EPUB, MOBI, FB2, TXT or PDF files into `books/` (subfolders are fine), eject, and unplug.
- **Library:** Recent, Title and Author tabs, as a list or as covers. Menu on a book opens its options: information, mark as finished, remove from recents, delete.
- **Reading:** the 5-way picks a book and centre opens it. Page keys or up/down turn pages; left/right go to the previous or next chapter. Menu opens the book menu (contents, go to %, bookmarks, text, night mode…). Back returns to where you opened the book, Home to Home. Your position is saved every 10 pages or every minute, and whenever the book closes.
- **Sleep screen:** after one idle minute, the cover of the book you are reading, or the Kindle's own sleep pictures elsewhere; *Own picture* in Settings uses `screensaver.png` (or `.jpg`) from the drive root. Any key brings back what was on screen. *Deep sleep* in Settings suspends the Kindle behind the sleep screen, (to RAM), so only the power key wakes it. It is off by default because resuming without Amazon's power daemon hung a Kindle 4; if you try it, `.lectio/log.txt` and `.lectio/suspend-dmesg.txt` say what happened.
- **Battery:** shown in the header of every screen; Settings › Battery shows the charge and how long it lasts at the current drain.
- **Games:** from Home. Sudoku, Checkers, and Chess with its strength set by Elo.
- **Language:** English or Italian, in Settings.
- **Power:** the Power key switches the Kindle off. Press it again to start.

Lectio has no USBNetwork or SSH. From now on, the drive is how you talk to it.

## 9. Updating, going back to stock

**Install an update** (no SSH needed):
1. Build it: `cd ~/Lectio && git checkout main && git pull && make release BACKUP=~/kindle-backup/kindle-full.img`.
2. Plug in the Kindle and copy `dist/lectio/.` into `lectio-flash/` as in step 6.
3. Create an empty file **`lectio-flash/DO_INSTALL`**, then eject and unplug. Lectio installs the update when the cable comes out, reboots, and writes a log to `lectio-flash/flash.log`.

**Back to Amazon's software:**
1. Cut the restore images out of your backup:
   ```sh
   cd ~/Lectio && make restore-images BACKUP=~/kindle-backup/kindle-full.img
   ```
   This writes `p1.img`, `p2.img`, `diags-kernel.img` and `SHA256SUMS` into `~/kindle-backup/`.
2. Plug in the Kindle and copy those four files into **`lectio-flash/backup/`** on the drive.
3. Create an empty file **`lectio-flash/DO_RESTORE`**, then eject and unplug. Lectio writes Amazon's system back, verifies it, and reboots into the stock Kindle software. The log is in `lectio-flash/flash.log`.

## 10. Troubleshooting

| Problem | What to do |
|---|---|
| Blank or garbled screen after install | Plug in USB. If the drive appears, read `.lectio/log.txt`: it records the display and input setup and any errors. Restore via `DO_RESTORE` (step 9) if needed. |
| A key does nothing | Best checked **before** step 7: over SSH on the stock Kindle, run `/mnt/us/lectio-flash/Lectio keys`, press every key once (each code is printed), then Ctrl+C. Compare with the `K_*` codes in `config.h`, fix, and rebuild. Do not use the `.lectio/keys` file on an installed Lectio: that mode never turns on USB, so you could not delete the file again without restoring. |
| Battery not shown | `.lectio/log.txt` lists the battery folders that were found. Set `BATTERY_DIR` in `config.h` to match. |
| A book has no cover / wrong title | Delete `.lectio/covers/` on the drive. Covers are rebuilt at the next start. |
| Neither the screen nor the drive works | You need USB recovery (i.MX serial-download mode). On the Kindle 4 NT it needs no soldering: with the Kindle off and its cable in the computer, hold the 5-way **Down**, press **Power** and keep Down held for about 15 seconds. The screen stays as it was, and the computer sees a Freescale USB device `15a2:0052` ("NS Blank CODEX"). Hold Power about 20 seconds to leave it. From there, see MobileRead's *"USB debricking for noobs (K4/K5)"* and *Kubrick* threads to write `kindle-full.img` back. This is why step 4 matters. |

Device facts and how they were verified are in [NOTES.md](NOTES.md).
