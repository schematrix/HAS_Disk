# Adding content

[Türkçe](../tr-TR/adding-content.md) · [All documents](../README.md)

Content is a list of Kiwix ZIM files in `config/content.conf`. The same list and the same script are used on the Pi and in Docker.

## Download something without changing the repo

To try a ZIM or keep a personal list, write a list file in the same format and pass it to the script:

```bash
sudo ./scripts/download-content.sh /path/my-list.conf                                    # Pi
docker compose exec has /opt/has/scripts/download-content.sh /library/my-list.conf      # Docker (the file inside ./library)
```

The admin panel only offers the lines of `config/content.conf`.

## Adding a ZIM to the default list

1. **Find the name.** Look the file up at [download.kiwix.org/zim](https://download.kiwix.org/zim/) or [library.kiwix.org](https://library.kiwix.org). The *prefix* is the file name without the date: `wikibooks_tr_all_maxi_2026-09.zim` → `wikibooks_tr_all_maxi`. The *folder* is the directory under `download.kiwix.org/zim/` (`wikibooks`, `other`, `zimit`, `stack_exchange`, …).
2. **Check the license.** The default list only holds content that allows commercial use. Content with a non-commercial (NC) license goes in as a commented-out line, so whoever wants it turns it on. The license is on the Kiwix library page of the book and in its ZIM metadata.
3. **`config/content.conf`:** add one line:

   ```
   wikibooks       wikibooks_tr_all_maxi                  # Vikikitap: açık ders ve el kitapları / open textbooks
   ```

   - `download-content.sh` downloads the newest version of each line.
   - The note after `#` shows in the admin panel. Write it in Turkish and English.
   - The panel groups by the language code in the prefix (`_tr_`, `_en_`, `_mul_`).
   - A line starting with `#` is skipped: large or optional content goes there.
4. **Homepage, `www/home/index.html`:** add an item to the right category in `CATS`:

   ```js
   { name:{tr:"Vikikitap", en:"Wikibooks (Turkish)"}, desc:{tr:"Açık ders kitapları.", en:"Open textbooks."},
     lang:"TR", size:"~27 MB", zim:"wikibooks_tr_all" },
   ```

   - `zim` is matched as a prefix: an installed `wikibooks_tr_all_maxi_2026-09.zim` matches `wikibooks_tr_all`.
   - `name` and `desc` take `{tr, en}`, or a plain string when it is the same in both languages.
   - `size` is only a fallback. The homepage shows the exact size from `sizes.json` (next step), or the size of the installed file from the disk.
5. **Sizes, `config/sizes.json`:** regenerate the starter list, so a box that has never been online shows the new size too:

   ```bash
   SIZES_OUT=config/sizes.json scripts/catalog-sizes.sh   # needs internet, fetches the 4.4 MB Kiwix catalog
   ```

   The Docker build does this by itself; an online box refreshes it at install, after downloads and (in Docker) every 6 hours. Regenerate it now and then even without new content: sizes change with every Kiwix release. If the catalog cannot be reached, the old file stays.
6. **Check.** Build the image and run the image test ([testing](./testing.md)), open `/admin` and look for the new row, download it, then open it from the homepage.

Vital information (first aid, the emergency page) must match its source word for word; give the source in the commit.

## Adding a service

Maps, Kolibri and the panels are modules: one file per service in `scripts/services.d/<name>.sh`. `scripts/services.sh` runs them (at install, and on every container start) and writes `services.json`, which the homepage and the panel read.

```bash
# shellcheck shell=bash disable=SC2034  # sourced by services.sh
label_tr="Harita"; label_en="Map"; url="/maps"
check(){ [ -f /library/www/maps/index.html ]; }       # 0 when installed
size(){ du -sbL /library/www/maps | cut -f1; }        # optional: bytes on disk when installed
typical=178257920                                     # optional: approximate bytes when not installed (give the source)
```

- `check` and `size` run on every start: keep them fast and offline.
- On the homepage, a `CATS` item with `url:"/maps", service:"maps"` turns on when the service is installed.
- A top menu link uses `data-service="maps"`; with several names the first installed one wins (for example `data-service="has-admin iiab-admin"`).
- Example: `scripts/services.d/maps.sh`.

## Texts

Button and message texts live in `www/home/has.js` (`TEXT[section][tr|en]`); a key missing in another language falls back to Turkish. The panel's error codes must exist in both languages; `go test` checks it.
