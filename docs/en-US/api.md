# Panel API

[Türkçe](../tr-TR/api.md) · [All documents](../README.md)

The admin panel (`admin/`, Go) serves a small JSON API under `/admin/api/`. The panel page uses it; it also works with `curl`. The prefix can be changed with `HAS_ADMIN_PREFIX` (default `/admin`).

## Rules for every request

- **Session:** logging in sets the `has_admin` cookie (`HttpOnly`, `SameSite=Strict`, path `/admin`, 12 hours). A session ends on logout, after 12 hours, or when the user's password changes.
- **Requests that change something** (`POST`) need:
  - a JSON body with `Content-Type: application/json`; anything else gets `415 json_required`;
  - not to come from another site: a browser's `Sec-Fetch-Site: cross-site` gets `403 cross_origin`;
  - a body of at most 64 KB.
- The box's address (IP, port, `box.lan`) is never checked, so the panel works however people reach it.
- **Failed logins:** after 5 wrong passwords (or setup codes) from one IP, every attempt waits; the wait starts at 1 minute and doubles up to 15 minutes. The answer is `429 too_many_attempts` with a `wait` field in seconds. A successful login clears the count.
- **Every response** carries `X-Frame-Options: DENY`, `X-Content-Type-Options: nosniff`, `Referrer-Policy: no-referrer`, `Cache-Control: no-store` and a `Content-Security-Policy` with `frame-ancestors 'none'`.

## Errors

```json
{"error_code": "wrong_password", "message": "Wrong password."}
```

`error_code` is fixed and meant for programs; `message` is a plain English explanation. The panel page shows its own text for each code in the selected language (`www/home/has.js`, section `admin.errors`); a test checks that every code exists in both languages.

| HTTP | `error_code` | When |
|---|---|---|
| 400 | `bad_request` | The body is not valid JSON or has the wrong shape |
| 400 | `invalid_name` | User name is not 2–32 characters of letters, digits, `.`, `_`, `-` |
| 400 | `short_password` | Password shorter than 10 characters |
| 400 | `choose_content` | Nothing selected (download, verify) |
| 400 | `not_in_list` | A selected item is not in `config/content.conf` |
| 400 | `invalid_file` | A file name is not a plain `*.zim` name (no paths) |
| 401 | `login_required` | No valid session |
| 401 | `wrong_login` | Wrong user name or password (the same answer for an unknown user) |
| 403 | `wrong_setup_code` | Wrong first-run setup code |
| 403 | `wrong_password` | Wrong password when deleting |
| 403 | `cross_origin` | The request came from another site |
| 404 | `file_not_found` | A file to delete or verify is not on the disk |
| 409 | `setup_done` | First-run setup was already done |
| 409 | `busy` | Another job (download, verify, library rebuild) is running |
| 415 | `json_required` | The body is not JSON |
| 429 | `too_many_attempts` | Too many failed attempts; `wait` says how many seconds |
| 500 | `content_unreadable` | `config/content.conf` could not be read |
| 500 | `server_error` | Anything else |

## Endpoints

| Method and path | Login | What it does |
|---|---|---|
| `GET /admin/api/session` | no | Is setup needed, who is logged in |
| `POST /admin/api/setup` | no | First-run setup: creates the user with the setup code |
| `POST /admin/api/login` | no | Log in |
| `POST /admin/api/logout` | no | Log out |
| `GET /admin/api/status` | yes | Disk, ZIM files, content list, services |
| `GET /admin/api/job` | yes | The current or last job and its output |
| `POST /admin/api/download` | yes | Download the selected items |
| `POST /admin/api/verify` | yes | Verify all or the selected ZIM files |
| `POST /admin/api/delete` | yes | Delete one or the selected ZIM files (password needed) |
| `POST /admin/api/job/stop` | yes | Stop the running job |

A wrong method (for example `GET /admin/api/delete`) gets `405`.

### `GET /admin/api/session`

```json
{"setup": true, "user": ""}
```

`setup: true` means no user exists yet and the page shows the setup form. After login `user` holds the name.

### `POST /admin/api/setup`

```json
{"code": "k3v9q-…", "user": "admin", "password": "at-least-10-chars"}
```

`200 {"user": "admin"}` and a session cookie. The code is in the container log, or `has-admin setup-code` prints it; it is deleted after use. Errors: `wrong_setup_code`, `invalid_name`, `short_password`, `setup_done`, `too_many_attempts`.

### `POST /admin/api/login`

```json
{"user": "admin", "password": "…"}
```

`200 {"user": "admin"}` and a session cookie. Errors: `wrong_login`, `too_many_attempts`.

### `POST /admin/api/logout`

Body `{}`. `200 {"ok": true}`; the session is removed on the server too.

### `GET /admin/api/status`

```json
{
  "checked": "2026-11-30T10:00:00+03:00",
  "disk": {"total": 1000204886016, "free": 52613349376},
  "zims": [{"name": "wikibooks_tr_all_maxi_2026-09.zim", "size": 26889216, "sha256": true}],
  "content": [
    {"folder": "wikibooks", "prefix": "wikibooks_tr_all_maxi", "note": "Vikikitap…", "lang": "tr",
     "installed": "wikibooks_tr_all_maxi_2026-09.zim", "size": 26889216,
     "latest": "wikibooks_tr_all_maxi_2026-09.zim", "latestSize": 26889216}
  ],
  "services": {"services": {"kiwix": {"installed": true, "label": {"tr": "Kütüphane", "en": "Library"}, "url": "/home/reader.html#library"}}}
}
```

- `disk`: bytes on the `/library` disk.
- `zims`: the files in `/library/zims/content`; `sha256: true` when a `.zim.sha256` sits next to it.
- `content`: every line of `config/content.conf`. `installed` / `size` when a file with that prefix is on the disk; `latest` / `latestSize` from the Kiwix catalog (`sizes.json`), so the page can say "new version available".
- `services`: the same `services.json` the homepage reads.

### `GET /admin/api/job`

```json
{"name": "download", "items": ["wikibooks_tr_all_maxi"], "running": true,
 "started": "2026-11-30T10:01:00+03:00", "exitCode": 0,
 "lines": [">> wikibooks_tr_all_maxi_2026-09.zim indiriliyor / downloading (25 MB)", "######### 42.5%"]}
```

- `name`: `download`, `verify` or `library`.
- `items`: the prefixes a download covers (the page uses it to mark rows).
- `lines`: the last 400 lines of the script's output. curl's progress bar replaces its own line instead of adding new ones. The full output of the last job is also kept in `/library/has-admin/last-job.log`.
- When the job ends: `running: false`, `finished` and `exitCode` (`0` success).

### `POST /admin/api/download`

```json
{"prefixes": ["wikibooks_tr_all_maxi", "nhs.uk_en_medicines"]}
```

`202 {"started": true}`. Only lines from `config/content.conf` can be chosen; if one prefix is unknown, nothing starts (`not_in_list`). No text from the request reaches the script. Runs `scripts/download-content.sh`, the same script as on the Pi.

### `POST /admin/api/verify`

`{}` verifies every ZIM; `{"files": ["a_2026-01.zim"]}` only those. `202 {"started": true}`. Errors: `choose_content` (empty list), `invalid_file`, `file_not_found`, `busy`.

### `POST /admin/api/delete`

```json
{"files": ["a_2026-01.zim", "b_2026-01.zim"], "password": "…"}
```

`{"file": "a_2026-01.zim", …}` deletes one. The logged-in user's password is checked again (wrong attempts count towards the login limit). If any name is invalid or missing, nothing is deleted. Each `.zim` and its `.zim.sha256` are removed, then the Kiwix library is rebuilt once. `200 {"removed": ["a_2026-01.zim", "b_2026-01.zim"]}`.

### `POST /admin/api/job/stop`

Body `{}`. `200 {"stopped": true}` (`false` if nothing was running). The script and its children (curl) get `SIGTERM`; a stopped download resumes where it left off next time.

## Example with curl

```bash
B=http://localhost:8080/admin/api
curl -c jar -H 'Content-Type: application/json' -d '{"user":"admin","password":"…"}' $B/login
curl -b jar $B/status
curl -b jar -H 'Content-Type: application/json' -d '{"prefixes":["nhs.uk_en_medicines"]}' $B/download
curl -b jar $B/job
```

## Command line (`has-admin`)

| Command | What it does |
|---|---|
| `has-admin` | Starts the server (Docker starts it on its own) |
| `has-admin setup-code` | Prints the first-run setup code, or says a user already exists |
| `has-admin reset-password <user>` | Resets the password to a random one and prints it |
| `has-admin reset-password <user> --stdin` | Sets a password of your choice: asked twice with hidden typing on a terminal, or read from a pipe |

A password change ends that user's open sessions. In Docker: `docker compose exec has has-admin …`.

| Variable | Default | Meaning |
|---|---|---|
| `HAS_ADMIN_ADDR` | `127.0.0.1:8090` | Listen address (behind nginx only) |
| `HAS_ADMIN_PREFIX` | `/admin` | URL prefix |
| `HAS_ADMIN_DATA` | `/library/has-admin` | Users, sessions, setup code, last job log |
| `HAS_REPO` | `/opt/has` | Where `scripts/` and `config/` are |
| `HAS_LIBRARY` | `/library` | The content disk |
| `KIWIX_LIB_CMD` | `iiab-make-kiwix-lib` (Docker: `kiwix-library`) | Command that rebuilds the Kiwix library after a delete or download |
