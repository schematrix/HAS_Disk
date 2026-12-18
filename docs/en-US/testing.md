# Testing

[Türkçe](../tr-TR/testing.md) · [All documents](../README.md)

Three layers, all runnable on your own machine and all run by CI on every push:

| Layer | What it checks | Where |
|---|---|---|
| Image test | The container as a whole: start-up, homepage, Kiwix, panel, persistence, security settings | `docker/test.sh` |
| Browser tests | The pages in real browsers on desktop, phones and tablets, old and new | `e2e/` |
| Code checks | Go tests, ShellCheck, hadolint, actionlint, Prettier | `admin/`, scripts, workflows |

## Image test (`docker/test.sh`)

```bash
docker build -f docker/Dockerfile -t has-disk:test .
docker/test.sh has-disk:test                            # about 2 min
docker/test.sh has-disk:test --download                 # also downloads a real ZIM through the panel (~15 MB, internet)
docker/test.sh has-disk:test --platform linux/arm/v7    # another platform through QEMU (slow)
```

It starts the container with the same hardening as `compose.yaml` (read-only root, most capabilities dropped, `no-new-privileges`) on port 18090 and checks, section by section: the image metadata, start-up, the web server (redirects, headers, gzip, files that must not be served, path traversal), first-run setup, CSRF and bad input, downloads and verification (`--download`), restart and persistence, the command line (`has-admin`), security (no root processes, only port 8080 open, no capabilities) and memory and shutdown time.

```
## web
ok   - / → /home/
ok   - gzip_static: unpacks to the same page: /home/
FAIL - … 
…
# size: 74 MB · memory: 11.3MiB · kiwix-tools 3.8.2 nginx version: nginx/1.30.8 alpine 3.24.4
# result: 153 ok, 0 failed
```

Each line is `ok` or `FAIL` with what was checked (in Turkish and English). The exit code is `0` only when nothing failed. On a failure the last 80 lines of the container log are printed; `HAS_TEST_LOGS=<file>` keeps the whole log.

| Variable | Default | Meaning |
|---|---|---|
| `HAS_TEST_PORT` | `18090` | Port for the test container |
| `HAS_TEST_TIMEOUT` | `240` | Seconds to wait for start-up (QEMU needs more) |
| `HAS_TEST_LOGS` | — | File to copy the container log to |

## Browser tests (`e2e/`)

They run in the official Playwright Docker image, so nothing is installed on your machine.

```bash
docker build -f docker/Dockerfile -t has-disk:test .
e2e/prepare.sh has-disk:test          # container on its own network, an account and two small ZIMs (internet)
e2e/run.sh                            # latest browsers, every device
e2e/run.sh 1.22.2 focal               # Chrome 102, Firefox 99, Safari 15.4
e2e/run.sh "" noble --project=iphone-se tests/reader.spec.js   # one device, one file
e2e/run.sh "" noble --shard=1/2       # half of the tests (what CI does)
```

- **Devices:** desktop Chromium, Firefox and WebKit; Android phones (Pixel, Galaxy S9+) and a tablet (Galaxy Tab S4); iPhone SE (320 px, the narrowest), a large iPhone, iPad Mini; Firefox at phone width.
- **Browser generations** (`.github/workflows/docker.yml`): the latest, Chrome 139 / Firefox 140 ESR / Safari 26, Chrome 130 / Firefox 131 / Safari 18, Chrome 128 / Firefox 128 ESR, Chrome 116 / Firefox 115 ESR / Safari 17, Chrome 109 / Firefox 107 / Safari 16.4, Chrome 102 / Firefox 99 / Safari 15.4. Older Playwright versions are locked in `e2e/package.json` under an alias; `run.sh` mounts the right one.
- **Files:** `home.spec.js` (homepage, emergency page), `reader.spec.js` (HAS reader), `admin.spec.js` (panel), `a11y.spec.js` (axe-core, WCAG 2.2 A/AA, light and dark theme; keyboard), `browsers.spec.js`.
- Tests run one at a time (one server with a shared job queue and login limit). A wrong password is never sent to the real server; the panel's error texts are tested with a mocked server answer.
- In CI a failed test is retried once; a test that passes only on the retry is reported as **flaky**, which the run summary shows. Treat flaky tests as bugs.
- Results: `e2e/playwright-report/` (HTML), and for failures `e2e/test-results/` with a screenshot and a trace (`npx playwright show-trace trace.zip`).

## Code checks

```bash
docker run --rm -v "$PWD/admin:/src" -w /src golang:1.27.3-alpine3.24 sh -c 'gofmt -l . ; go vet ./... && go test ./...'
docker run --rm -v "$PWD:/mnt" -w /mnt koalaman/shellcheck:v0.10.0 --severity=warning $(git ls-files '*.sh')
docker run --rm -i hadolint/hadolint:v2.15.1 < docker/Dockerfile
docker run --rm -v "$PWD:/repo" -w /repo rhysd/actionlint:1.7.7
npx prettier@3.10.0 --check .
```

The Docker build also runs `go vet` and `go test`; the image is not built if they fail.

## CI (`.github/workflows/docker.yml`)

On every push to any branch, on pull requests, weekly and by hand:

1. **Dockerfile + compose:** hadolint and `docker compose config`.
2. **Build linux/amd64:** builds the amd64 image once and hands it on as an artifact.
3. **Test per platform:** `docker/test.sh` on amd64 (with `--download` and a compose start), arm64 (on an ARM runner), arm/v7, arm/v6 (QEMU) and 386. Each job leaves a report named after the platform, OS and Docker version (`environment.txt`, `packages.txt`, `test.txt`, the container log).
4. **E2E:** seven browser generations × two shards = 14 jobs, waiting only for the amd64 image.
5. **Publish:** only from `main` or a `v*` tag and only when everything passed: pushes the multi-platform image to `ghcr.io`.

A run takes about 8 minutes.
