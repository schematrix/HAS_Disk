# Decisions

[Türkçe](../tr-TR/decisions.md) · [All documents](../README.md)

Why things are the way they are, with the measurements behind them. Measurements were taken in Docker on a Windows machine, not on a Pi; the method and raw numbers are in the Docker pull request ([#66](https://github.com/schematrix/HAS_Disk/pull/66)).

## Structure

**Docker lives in this repo and uses the same scripts as the Pi.** A separate fork falls behind. The image keeps the Internet-in-a-Box layout (`/library/zims`, `/library/www/html`), so `install-homepage.sh`, `download-content.sh` and `verify-content.sh` run unchanged in both.

**Services are modules (`scripts/services.d/`).** The homepage used to show maps, Kolibri and the admin console as installed even when they were not. Each service is now a small file that says whether it is installed; the result goes to `services.json`. Without the file the homepage behaves as before.

**The panel does not install or remove services (yet).** On a Pi that means running Internet-in-a-Box's installer as root from a web page (long, needs internet, can break the system if interrupted); in Docker it would turn the panel into a remote software installer. Maps can become a one-click download (they are files) after the maps PR; Kolibri needs its own solution. Open.

## Admin panel

**Go, standard library only.** Measured on the same endpoint (`/api/status`, 300 ZIM entries + disk), 3,000 requests, 50 concurrent:

| | Go | Python |
|---|---|---|
| Requests/s, 1 core | **1,918 req/s** | 49 req/s |
| Requests/s, 0.25 core | **437 req/s** | 8 req/s |
| Slowest 1%, 0.25 core | **397 ms** | 11.7 s |
| Memory | **2–10 MB** | 11–19 MB |
| Added to the image | **6.6 MB** | 42.3 MB |

Many people connect to the box in a disaster, often on weak hardware, so the 0.25-core numbers matter most. No third-party modules: nothing to audit or update.

**No default password.** A default password is never changed on many boxes. The first account needs a one-time code from the log; a forgotten password is reset from the command line (like Uptime Kuma), not from the web.

**CSRF protection does not compare addresses.** The first version compared the request's origin with the box's address and blocked logins whenever the box was reached by another name or port (IP, `box.lan`, a forwarded port). In a disaster nobody knows which address people use. Now: JSON body required, `Sec-Fetch-Site: cross-site` refused, `SameSite=Strict` cookie.

## Downloads and content

**curl instead of wget.** Resumes reliably (`-C -`, 5 retries) and drops a dependency: Alpine's wget 1.25.0 had two high-severity issues without a fix at the time.

**Official static kiwix-tools, pinned by version and SHA-256.** The same binaries Kiwix publishes, for every platform, without depending on a distribution's package.

**kiwix-manage stays (20 MB).** It builds `library.xml`. Writing that file another way would lose the book metadata (titles, languages) the catalog and the reader use.

**Exact sizes from the Kiwix catalog.** The "~" estimates in `content.conf` and on the homepage were often wrong. `catalog-sizes.sh` writes the real sizes to `sizes.json` at install, after downloads, every 6 hours in Docker and at build time; without internet the last known values stay. The map's size is measured on the device.

## Web server

**The Kiwix catalog is cached for 10 seconds.** Kiwix builds the catalog on every request. With the cache and `proxy_cache_lock`, a burst of clients costs one build. Kiwix sends `max-age=0`, which has to be ignored; without that every request waited 5 seconds on the lock. Kiwix catalog, 4 cores: 8,440 → **35,569 req/s**.

**No kept-open connections to Kiwix.** kiwix-serve runs with few threads and idle connections kept them busy: articles 4,469 req/s with keep-alive, **6,820 req/s** without.

**Precompressed pages (`gzip_static`).** nginx compressed every page on every request. The Docker start now writes a `.gz` copy of each page. Homepage on one core: 962 → **21,036 req/s**. (`ab` speaks HTTP/1.0, which nginx does not compress by default; these numbers come from `wrk`.)

**At most 4 nginx workers.** One worker per core started 17 workers in Docker Desktop's VM. Four are plenty for one Wi-Fi access point; idle memory 19.3 → **11.3 MiB** on a 16-core machine (no change on a 4-core Pi).

**kiwix-serve keeps its default 4 threads.** Tried 2, 4, 8 and 16: on 4 cores, 16 threads made search ~30% faster but doubled the slowest 1% for articles; on one core 8 and 16 slowed everything down.

**util-linux-misc removed (2.3 MB).** It was there only for `mountpoint`; `findmnt --mountpoint` (already in the image and on the Pi) reads the mount table instead. Image 76.5 → 73.8 MB.

## Reader

**A reader page around Kiwix.** kiwix-serve 3.8 serves book pages to be shown inside its own viewer; opened directly, their links do not work. The HAS reader shows them in a frame with its own bar (home, library, source, search, random), so links from the homepage open somewhere useful.

**"All sources" searches one language.** Kiwix refuses to search books in different languages together (by design, [libkiwix#838](https://github.com/kiwix/libkiwix/pull/838)). The reader adds `books.filter.lang` and offers a language picker; suggested upstream: [libkiwix#1434](https://github.com/kiwix/libkiwix/issues/1434).

## Pages

**The emergency page in English uses the original wording where it exists.** The CDC and EPA parts are quoted from the English pages; the AFAD and Istanbul health directorate parts are translated and say so. Vital information must match its source.

**Lighthouse was used to find bugs, not for scores.** It found layout shifts while loading and a `favicon.ico` 404 on every page; those were fixed. SEO and HTTPS scores do not apply to an offline box served over `http://box.lan`.

## CI

**The amd64 image is built once; the browser tests are split in two per generation.** After the Docker and browser-test workflows were merged, the browser tests waited for all five platform tests and a run took 12–13 minutes. Now they wait only for the amd64 image and run as 14 parallel jobs (GitHub Free allows 20 at once): **~8 minutes**, with the same coverage.
