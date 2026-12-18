# Troubleshooting

[Türkçe](../tr-TR/troubleshooting.md) · [All documents](../README.md)

Start with the health check on a Pi (`./scripts/status.sh`) or the container state in Docker (`docker compose ps`, `docker compose logs has`). What their output means is in the [guide](./guide.md#check-the-box).

## Docker

**The page opens on the computer but not on a phone.**
On Linux nothing else is needed: Docker adds the port to the firewall. On Windows and macOS the OS firewall must allow Docker Desktop once:
- Windows: Windows Security → Firewall & network protection → Allow an app through firewall → tick **Private** for **Docker Desktop Backend**; the home network must be "Private" under Settings → Network & internet.
- macOS: System Settings → Network → Firewall → Options → allow incoming connections for Docker.
- Guest networks and Wi-Fi extenders with "client isolation" do not let devices see each other.

**`docker compose up -d` says the image cannot be pulled.**
The image is published only after the Docker work is merged. Until then build it: `docker compose up -d --build`.

**The container keeps restarting or is `(unhealthy)`.**
`docker compose logs has` shows why. If kiwix-serve or nginx stops, the container stops and Docker restarts it; a stopped panel restarts on its own and is not a reason.

**The 386 image has no network.**
Only on Docker 29.4.2: its security profile blocked the 32-bit x86 network call ([moby/profiles#21](https://github.com/moby/profiles/pull/21)). Update Docker (29.4.3 or later).

**Port 8080 is taken.** `HAS_PORT=8081 docker compose up -d`.

## Admin panel

**Forgot the password.** `docker compose exec has has-admin reset-password <user>` (random) or `… --stdin` (your own). See [admin panel](./admin-panel.md#forgot-the-password).

**"Too many attempts. Try again in N s."** Five wrong passwords from this device; wait the time shown (at most 15 minutes). A successful login clears it.

**"Another job is running; wait for it to finish."** Only one download, verification or library rebuild runs at a time. Wait, or press **Stop** in the Job section.

**A download failed (row says "Failed").** The Job section shows the line starting with `!!`; the meanings are in the [guide](./guide.md#5-download-content). Running the download again resumes it.

**The setup code is not in the log.** A user already exists (`docker compose exec has has-admin setup-code` says so). Reset that user's password instead.

## Homepage and reader

**A book is listed but says "not installed yet".** Its ZIM is not on the device, or its name changed in the Kiwix catalog. Download it from the panel or with `download-content.sh`.

**The library page stays empty in an old browser.** Kiwix's library page cannot draw its list in older browsers (e.g. Chrome 102, Safari 15); after a few seconds the reader lists the books on the device itself.

**Search across "All sources" only shows one language.** Kiwix does not search books in different languages together; the reader searches the language chosen next to "All sources" ([kiwix/libkiwix#1434](https://github.com/kiwix/libkiwix/issues/1434)).

**Book collections (Water Treatment, Knots, Food for Preppers, Post-Disaster, Medicine) keep loading.** They keep their book list in the browser's local database. iPhone Safari private tabs and the captive portal window block that; open them in a normal Safari tab.

**A newly downloaded book does not appear.** The Kiwix catalog is cached for 10 seconds; reload. If it still does not appear, rebuild the library: Pi `sudo iiab-make-kiwix-lib`, Docker `docker compose exec has kiwix-library`.

## Raspberry Pi

**`ssh user@hostname.local` stops working after install.** Internet-in-a-Box renames the Pi to `box`: use `ssh user@box.local` or the IP address (`arp -a` on your computer, or the router's device list).

**The hotspot does not appear.** Connect over Ethernet, check `sudo iiab-diagnostics`, and make sure the install finished: `/etc/iiab/install-flags/iiab-complete` must exist.

**"invalid WPA passphrase length" in the log.** Wi-Fi passwords must be 8–63 characters. Fix `hostapd_password` in `/etc/iiab/local_vars.yml` and `wpa_passphrase` in `/etc/hostapd/hostapd.conf`, then `sudo systemctl restart hostapd`.

**Devices say "incorrect password" or drop after a few seconds.** Usually the hotspot bridge `br0` is down (`ip -br addr show br0`, `bridge link`). The fix is in the [README](../../README.md#troubleshooting).

**Map downloads fail with "connection reset by peer".** The map server is blocked in some countries (e.g. Turkey). The README shows how to use Cloudflare WARP for the download.

**The disk is full or read-only.** The red warning at the top of the homepage comes from `disk-health.sh`. Check with `sudo ./scripts/disk-health.sh`; remove content from the list or use a bigger disk; a read-only remount usually means file system errors (run `fsck` with the disk unmounted).

**Under-voltage warning.** Use a 5V/5A supply; a weak supply or battery can corrupt the disk.

**Restoring the original homepage:** `sudo cp /library/www/html/home/index.html.iiab-original /library/www/html/home/index.html`
