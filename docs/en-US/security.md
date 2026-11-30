# Security

[Türkçe](../tr-TR/security.md) · [All documents](../README.md)

## What the box is for

The box serves content to the people on its own network (the Pi's Wi-Fi hotspot, or the local network of the Docker machine). It is **not meant to be reachable from the internet.** It serves plain HTTP: there is no certificate an offline box could use on `box.lan`.

| Risk | What is done |
|---|---|
| Someone on the network changes or deletes content | Only the admin panel can, and only after login; deleting asks for the password again |
| Password guessing | After 5 wrong attempts from one IP, a wait from 1 minute up to 15 minutes |
| A web page on another site makes the browser act in the panel (CSRF) | JSON body required, `Sec-Fetch-Site: cross-site` refused, `SameSite=Strict` cookie |
| The panel shown inside another site (clickjacking) | `X-Frame-Options: DENY`, CSP `frame-ancestors 'none'` |
| Passwords leaking from the disk | PBKDF2-SHA256 with 600,000 rounds and a random salt; sessions stored as a hash, not the cookie itself |
| Reading files that should not be served | The web root is `/library/www/html`; ZIM files, `library.xml` and panel data are outside it; `../` paths are refused |
| A bug in a service taking over the system | In Docker: no root processes except the panel, read-only root file system, `no-new-privileges`, only `SETUID`, `SETGID`, `DAC_OVERRIDE` kept |

**Wi-Fi:** the panel password travels unencrypted on the network. Use a hotspot password (WPA2) so only people who joined can see the traffic, and do not forward port 8080 from your router.

## Accounts

- No default password. The first account is created with a one-time setup code written to the log; the code file is readable only by root (`600`) and is deleted after use.
- Panel data is in `/library/has-admin` (`700`): `users.json`, `sessions.json` (both `600`), the setup code and the last job log.
- A session lasts 12 hours, ends on logout and when the password changes. Password reset needs access to the machine (`has-admin reset-password`), not the web page.

## What runs where (Docker)

| Process | User | Listens on |
|---|---|---|
| nginx | `has` (not root) | `0.0.0.0:8080`, the only port open to the outside |
| kiwix-serve | `has` | `127.0.0.1:8081`, behind nginx |
| has-admin (panel) | root (the download script writes to `/library`) | `127.0.0.1:8090`, behind nginx |

If the panel stops, only the panel restarts; the homepage and Kiwix stay up.

## What the box records

- **No access log:** nginx does not record who opened which page (`access_log off`).
- The panel keeps the output of the last job (`last-job.log`) and the sessions; no visitor data.
- Docker's own log has the start-up messages and errors (`docker compose logs has`).

## When the box connects out

Only for content, and only when it has internet:

| When | To | Why |
|---|---|---|
| Downloading content (by hand or from the panel) | `library.kiwix.org` (catalog), `download.kiwix.org` and its mirrors | Find the newest version, download it, get its SHA-256 |
| At start and every 6 hours (Docker), at install (Pi) | `library.kiwix.org` | Refresh the exact sizes (`sizes.json`); without internet nothing is sent and the old file stays |
| While building the image | `download.kiwix.org`, Alpine and Go package servers, `library.kiwix.org` | Build-time only |

No telemetry, no update check, no other address. Without internet everything keeps working.

## Supply chain

- Base image pinned to a version (`alpine:3.24.4`, `golang:1.27.3-alpine3.24`); kiwix-tools pinned to a version and a SHA-256 per platform.
- `apk upgrade` on every build picks up Alpine security fixes; the image is rebuilt weekly.
- The panel uses only Go's standard library (no third-party modules).
- GitHub Actions are pinned to version tags; the image is published only from `main` or a `v*` tag, after every test passed.

## Reporting a problem

Open an issue in the repository. For something that should not be public, contact the maintainer directly through GitHub first.
