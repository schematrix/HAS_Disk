# Install and update guide

[Türkçe](../tr-TR/guide.md) · [All documents](../README.md)

There are two ways to run HAS_Disk:

| | Raspberry Pi (Internet-in-a-Box) | Docker |
| --- | --- | --- |
| For | A Pi 5 that becomes the box itself: Wi-Fi hotspot, maps, Kolibri | Any computer that already runs Docker: PC, laptop, NAS, a 64-bit Pi |
| Wi-Fi hotspot | Yes, set up by the installer | No; the computer's own network is used |
| Maps, Kolibri, IIAB console | Yes | No |
| Admin panel (`/admin`) | IIAB console | HAS panel ([admin panel](./admin-panel.md)) |
| Install time | 30–60 min + content downloads | A few minutes + content downloads |

Both use the same scripts (`scripts/`), the same content list (`config/content.conf`) and the same folder layout (`/library`).

The scripts print every message in Turkish and English (`Türkçe / English`); the tables below quote the English half.

## Raspberry Pi

The hardware list is in the [README](../../README.md#hardware). Steps 1–5 need internet.

### 1. Operating system

Flash **Raspberry Pi OS Lite (64-bit)** to the SD card with [Raspberry Pi Imager](https://www.raspberrypi.com/software/). In Imager's settings enable SSH and set a user name and password. Boot the Pi with the SSD attached and connect it to your router with Ethernet.

### 2. Get the repo

```bash
sudo apt update && sudo apt full-upgrade -y
sudo apt install -y git
git clone https://github.com/schematrix/HAS_Disk.git
cd HAS_Disk
chmod +x install.sh scripts/*.sh
```

The repo used to be called `HAS_Prepper_Disk`; GitHub redirects the old address.

### 3. Mount the SSD at `/library`

Find the disk with `lsblk` (usually `nvme0n1`), then:

```bash
sudo ./scripts/setup-ssd.sh /dev/nvme0n1
```

| Output | Meaning |
| --- | --- |
| `!!! /dev/nvme0n1 is not ext4 (…). It will be formatted and EVERYTHING ON IT ERASED.` | The disk has another file system. The script asks before formatting; answer no if the disk holds data you need. |
| `Warning: /library is not empty and will be hidden by the SSD` | Files already in `/library` on the SD card will not be visible while the SSD is mounted (they are not deleted). |
| `UUID=…  /library  ext4  defaults,noatime,nofail  0  2` | The line added to `/etc/fstab`; `nofail` lets the Pi boot even if the SSD is missing. |
| `done: /dev/nvme0n1 -> /library` | Mounted, and mounted again at every boot. |
| `/dev/nvme0n1 already mounted at /library` | Nothing to do. |

### 4. Install

```bash
sudo ./install.sh
```

The script asks for the Wi-Fi name and password (8–63 characters), writes the settings and installs Internet-in-a-Box. **If the Pi reboots or the install stops, run the same command again;** it continues where it left off.

| Output | Meaning |
| --- | --- |
| `Warning: /library is not on a separate disk. Content will go to the SD card.` | Step 3 was skipped. You can continue (it asks), but large content will fill the SD card. |
| `settings written: /etc/iiab/local_vars.yml` | The Wi-Fi name, password and the settings from `config/iiab-overrides.yml` were written. |
| `if the Pi reboots, run again: sudo ./install.sh` | Expected during the install. |
| `ZIM warnings are expected before downloading content.` | The health check at the end complains about missing ZIM files; that is normal before step 5. |

Internet-in-a-Box asks three things of its own: a password for the `iiab-admin` user (used for `http://<pi-ip>/admin`, write it down), a key press to confirm you will re-run the command if something goes wrong, and Enter to reboot at the end. After the reboot run `sudo ./install.sh` once more; it skips the finished part and installs the homepage.

### 5. Download content

Choose what to download in `config/content.conf` ([adding content](./adding-content.md)), then:

```bash
sudo ./scripts/download-content.sh
```

The defaults need about 160 GB and can take many hours. If a download stops, run the script again: it resumes. For each line it looks up the newest version in the Kiwix catalog, checks free space (keeping 5 GB free, `RESERVE_GB`), downloads with resume and verifies the SHA-256 checksum.

| Line starts with | Meaning |
| --- | --- |
| `>> Kiwix catalog …` / `>> … downloading (… MB)` | Work starts: catalog lookup, or a download with its size. A progress bar follows. |
| `== … already present` | That version is already on the disk. Nothing downloaded. |
| `sha256 verifying checksum` / `sha256 checksum OK` | The downloaded file matches the publisher's checksum. |
| `warning: no .sha256 published, accepted unverified` | Kiwix did not publish a checksum for this file; it is kept, but not verified. |
| `OK … done` | Downloaded, verified and moved into place. |
| `-- removing old version …` | A newer version arrived; the older file and its `.sha256` are removed. |
| `-- removing stale partial download …` | A half-finished download of an older version is removed. |
| `!! … not found in the Kiwix catalog` | The name in `content.conf` changed or was retired. Check [download.kiwix.org/zim](https://download.kiwix.org/zim/). |
| `!! not enough space: needed … MB + 5 GB headroom, free … MB` | Skipped. Free space or remove items from the list. |
| `!! … download failed (re-run to resume)` | Network problem. Run the script again. |
| `!! … checksum mismatch, corrupt file deleted` | The file was damaged; it was deleted. Run the script again. |
| `!! catalog unreachable, falling back to directory listings` | The catalog did not answer; the script finds files from the download folders instead. |
| `>> rebuilding Kiwix library` | The library is rebuilt so the new books appear without a restart. |

The script exits with `0` when everything succeeded and `1` when at least one item failed (the others still finish).

If an SSD is configured for `/library` but not mounted, the script stops before downloading: reconnect it, run `sudo mount /library` and retry.

### 6. Maps

Open `http://<pi-ip>/admin` (user `iiab-admin`) and choose the regions in the maps section of **Install Content**.

### 7. Use it

Join the Wi-Fi network you created and open **<http://box.lan/home>**.

### Check the box

```bash
./scripts/status.sh
```

It only reads and needs no `sudo`. Each line starts with `OK` (fine) or `!!` (problem, with the fix next to it): free space, the `/library` disk, web / Kiwix / hotspot / DHCP services, the hotspot bridge, missing or unfinished ZIMs, ZIMs not yet in the Kiwix library, CPU temperature and under-voltage. The last line says `all good` or `N problem(s) found`; the exit code is `0` or `1`, so it can run from cron. Fixes are in [troubleshooting](./troubleshooting.md).

```bash
sudo ./scripts/disk-health.sh
```

Checks the disk and the power supply (also every 6 hours on its own). `OK disk and power healthy`, or `!!` lines; the same warnings show in red at the top of the homepage.

```bash
./scripts/verify-content.sh                  # /library/zims/content
./scripts/verify-content.sh /media/backup    # another folder or one .zim file
```

Checks every ZIM offline against the saved `.zim.sha256` (or with `zimcheck` when there is none: `sudo apt install zim-tools`). `>> checking: …` for each file, `!!` for a failure, and a summary `N ZIM checked, M failed`. Exit code `0` all good, `1` a check failed, `2` the check could not start (for example no complete ZIM files).

## Docker

Needs Docker with Compose v2 (`docker compose version`). Platforms: `linux/amd64`, `linux/arm64`, `linux/arm/v7`, `linux/arm/v6`, `linux/386`.

### Start

```bash
git clone https://github.com/schematrix/HAS_Disk.git && cd HAS_Disk
docker compose up -d --build
```

`--build` builds the image on your machine (a few minutes). Once the image is published at `ghcr.io/schematrix/has-disk`, `docker compose up -d` downloads it instead.

Homepage: `http://<device-ip>:8080/home/`. Content goes to `./library` next to `compose.yaml`.

| Setting | Example | What it does |
| --- | --- | --- |
| `HAS_PORT` | `HAS_PORT=80 docker compose up -d` | The port on your machine (default 8080). |
| `HAS_LIBRARY` | `HAS_LIBRARY=/mnt/ssd/library docker compose up -d` | Where content and panel data are kept (default `./library`). |
| `NGINX_WORKERS` | in `compose.yaml` under `environment:` | nginx workers; default is the core count, at most 4. |

These can also go into a `.env` file next to `compose.yaml`.

### First login

```bash
docker compose logs has | grep "setup code"
```

```
2026/11/30 10:00:00 İlk kurulum: /admin/ adresinde kullanıcı oluşturun. Kurulum kodu / first-run setup code: k3v9q-…
```

Open `http://<device-ip>:8080/admin/`, enter the code and choose a user name and password. The code works once and is deleted afterwards. `docker compose exec has has-admin setup-code` prints it again (or says a user already exists). Details: [admin panel](./admin-panel.md).

### Download content

From the panel (choose, then **Download selected**), or:

```bash
docker compose exec has /opt/has/scripts/download-content.sh
```

The output is the same as on the Pi (table above). Kiwix sees the new books without a restart.

### Check

```bash
docker compose ps                                          # STATUS: Up … (healthy)
docker compose exec has /opt/has/scripts/verify-content.sh
docker compose logs has                                    # nginx, Kiwix and panel messages
```

`(healthy)` means the homepage answers inside the container. `(unhealthy)` means it has not answered for a few minutes; check the log.

## Updating

| What | Raspberry Pi | Docker |
| --- | --- | --- |
| HAS (homepage, scripts, panel) | `cd HAS_Disk && git pull && sudo ./scripts/install-homepage.sh` | `git pull && docker compose up -d --build` (or `docker compose pull && docker compose up -d` with the published image) |
| Content | `sudo ./scripts/download-content.sh` | `docker compose exec has /opt/has/scripts/download-content.sh`, or the panel |
| Internet-in-a-Box | See the [Internet-in-a-Box documentation](https://wiki.iiab.io/go/FAQ) | — |

Content updates use the same script as the first download: `== … already present` means up to date; when a newer version is downloaded and verified, the old file is removed (`-- removing old version`). The panel shows "new version available" when the catalog has a newer file.

In Docker the container is replaced on update, but everything in `./library` stays: ZIM files, users and sessions (`library/has-admin`).

## Backup and moving

- Everything the box keeps is under `/library` (Docker: the `HAS_LIBRARY` folder): `zims/content/` (ZIM files and their `.zim.sha256`), `has-admin/` (panel users), `www/html/home/` (homepage, regenerated on start).
- Copy each `.zim` together with its `.zim.sha256`, then check the copy offline: `./scripts/verify-content.sh /path/to/copy`.
- To move a Docker box, stop it (`docker compose down`), copy the `library` folder, start it on the new machine.

## Removing

- Docker: `docker compose down` stops and removes the container; `./library` stays. Delete that folder to remove the content too.
- Pi, original homepage back: `sudo cp /library/www/html/home/index.html.iiab-original /library/www/html/home/index.html`

## References

- [Internet-in-a-Box](https://github.com/iiab/iiab) and its [FAQ](https://wiki.iiab.io/go/FAQ)
- [Kiwix](https://kiwix.org), [kiwix-serve](https://wiki.kiwix.org/wiki/Kiwix-serve), ZIM files: [download.kiwix.org/zim](https://download.kiwix.org/zim/)
- [Raspberry Pi Imager](https://www.raspberrypi.com/software/)
- [Docker Compose](https://docs.docker.com/compose/)
