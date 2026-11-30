# Admin panel

[Türkçe](../tr-TR/admin-panel.md) · [All documents](../README.md)

The HAS admin panel runs in the Docker image at `http://<device-ip>:8080/admin/`. It downloads, verifies and deletes content with the same scripts as the Pi. On the Pi the Internet-in-a-Box console is at `/admin` instead; the HAS panel is not installed there yet. The API behind the page: [panel API](./api.md).

## First setup

1. Get the setup code: `docker compose logs has | grep "setup code"` or `docker compose exec has has-admin setup-code`.
2. Open `/admin/`, enter the code, choose a user name (2–32 characters: letters, digits, `.`, `_`, `-`) and a password (at least 10 characters).
3. You are logged in. The code is deleted and cannot be used again; there is no default password.

## Logging in and out

- The session lasts 12 hours and survives a container restart. **log out** at the top ends it on the server too.
- After 5 wrong passwords from one device the panel makes you wait (1 minute, doubling up to 15 minutes); the page says how long.

### Forgot the password

```bash
docker compose exec has has-admin reset-password admin            # resets it to a random password and prints it
docker compose exec has has-admin reset-password admin --stdin    # asks twice for a password of your choice (hidden)
```

Both end the user's open sessions.

## The page

| Section | What it shows |
|---|---|
| **Status** | Disk used / free / total, number and size of ZIM files, when it was checked |
| **Services** | Every service module (Kiwix, maps, Kolibri, admin): installed or not, with a link when installed |
| **Content** | Every line of `config/content.conf`, one table per language (Turkish, English, multilingual) |
| **Job** | The running or last job (download, verification, library rebuild) and its output |

### Content table

Each row: the ZIM name, its folder and the newest size in the Kiwix catalog, the note from `content.conf`, and whether it is on the device (file name and size). When the catalog has a newer file than the one on the device, the row says **New version available**.

- Tick rows, or tick a group header to select the whole language. The selection can span groups and survives the page refreshing itself.
- **Download selected**: downloads the newest version of each selected item (resumes if interrupted).
- **Verify selected**: checks the selected files that are on the device against their SHA-256; **Verify all**: every file.
- **Delete selected** / **Delete** on a row: opens a dialog listing the files and asks for your password again. If one of the files is missing, nothing is deleted.

After a job starts or a delete finishes, those ticks clear, so nothing is downloaded twice by accident.

### While a job runs

- The rows of a download say **Queued**, **Downloading 42.5%**, **Downloaded** or **Failed (details in the Job section)**.
- A notice at the bottom says when a download starts and when a download or verification finishes or ends with an error. Close it with **×**; it closes by itself after a few seconds (errors stay longer). Screen readers announce it.
- Only one job runs at a time; another one gets "Another job is running; wait for it to finish.".
- **Stop** ends the running job. A stopped download resumes where it left off next time.

## Language and theme

TR / EN and the theme (system, dark, light) at the top; the choice is shared with the homepage, the reader and the emergency page.

## What the panel does not do

- It does not install or remove services (maps, Kolibri); see [decisions](./decisions.md).
- It does not edit `content.conf`; add content as in [adding content](./adding-content.md).
- It does not manage more than one user from the page; a second user can be added only by setting its password with `has-admin reset-password <name>`.
