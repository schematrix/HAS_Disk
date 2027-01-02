package main

// HTTP uçları. Sayfa tek HTML (web/index.html); veri JSON uçlarından gelir.
// HTTP endpoints. The page is one HTML file (web/index.html); data comes from the JSON endpoints.

import (
	"bufio"
	"crypto/subtle"
	"embed"
	"encoding/json"
	"io"
	"net"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
	"syscall"
	"time"
)

//go:embed web/index.html
var webFS embed.FS

const cookieName = "has_admin"

type app struct {
	cfg  config
	st   *store
	ses  *sessions
	lim  *limiter
	work *job
}

func newApp(cfg config, st *store) *app {
	return &app{cfg: cfg, st: st,
		ses:  newSessions(filepath.Join(cfg.data, "sessions.json")),
		lim:  &limiter{m: map[string]*attempts{}},
		work: newJob(cfg.data)}
}

func (a *app) routes() http.Handler {
	p := a.cfg.prefix
	mux := http.NewServeMux()
	mux.HandleFunc("GET "+p+"/{$}", a.page)
	mux.HandleFunc("GET "+p, func(w http.ResponseWriter, r *http.Request) { http.Redirect(w, r, p+"/", http.StatusFound) })
	mux.HandleFunc("GET "+p+"/api/session", a.sessionInfo)
	mux.HandleFunc("POST "+p+"/api/setup", a.post(a.setup))
	mux.HandleFunc("POST "+p+"/api/login", a.post(a.login))
	mux.HandleFunc("POST "+p+"/api/logout", a.post(a.logout))
	mux.HandleFunc("GET "+p+"/api/status", a.auth(a.status))
	mux.HandleFunc("GET "+p+"/api/job", a.auth(a.jobStatus))
	mux.HandleFunc("POST "+p+"/api/download", a.post(a.auth(a.download)))
	mux.HandleFunc("POST "+p+"/api/verify", a.post(a.auth(a.verify)))
	mux.HandleFunc("POST "+p+"/api/delete", a.post(a.auth(a.remove)))
	mux.HandleFunc("POST "+p+"/api/job/stop", a.post(a.auth(a.stopJob)))
	return headers(mux)
}

func headers(h http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("X-Content-Type-Options", "nosniff")
		w.Header().Set("X-Frame-Options", "DENY")
		w.Header().Set("Referrer-Policy", "no-referrer")
		w.Header().Set("Cache-Control", "no-store")
		w.Header().Set("Content-Security-Policy", "default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; frame-ancestors 'none'")
		h.ServeHTTP(w, r)
	})
}

func writeJSON(w http.ResponseWriter, code int, v any) {
	w.Header().Set("Content-Type", "application/json; charset=utf-8")
	w.WriteHeader(code)
	json.NewEncoder(w).Encode(v)
}

// Hata yanıtı: {"error_code": "...", "message": "..."}. Sayfa error_code'a göre seçili dilde metin gösterir
// (www/home/has.js, admin.errors); message İngilizce açıklamadır (curl, kayıt, yeni istemciler için).
// Error response: {"error_code": "...", "message": "..."}. The page localizes by error_code
// (www/home/has.js, admin.errors); message is a plain English explanation (for curl, logs, other clients).
var errorMessages = map[string]string{
	"json_required":      "The request body must be JSON.",
	"cross_origin":       "Requests from another origin are not allowed.",
	"login_required":     "Log in first.",
	"setup_done":         "Setup is already done.",
	"bad_request":        "Bad request.",
	"wrong_setup_code":   "Wrong setup code.",
	"wrong_login":        "Wrong user name or password.",
	"wrong_password":     "Wrong password.",
	"too_many_attempts":  "Too many attempts; try again later.",
	"content_unreadable": "Could not read config/content.conf.",
	"choose_content":     "Choose content to download.",
	"not_in_list":        "This item is not in config/content.conf.",
	"invalid_file":       "Invalid file name.",
	"file_not_found":     "File not found.",
	"busy":               "Another job is running.",
	"invalid_name":       "User name must be 2-32 characters: letters, digits, . _ -",
	"short_password":     "Password must be at least 10 characters.",
	"server_error":       "Server error.",
}

func fail(w http.ResponseWriter, status int, code string) {
	writeJSON(w, status, map[string]string{"error_code": code, "message": errorMessages[code]})
}

func failWait(w http.ResponseWriter, d time.Duration) {
	writeJSON(w, http.StatusTooManyRequests, map[string]any{
		"error_code": "too_many_attempts", "message": errorMessages["too_many_attempts"], "wait": int(d.Seconds())})
}

// clientIP: nginx arkasındayken (bağlantı 127.0.0.1'den) X-Real-IP'ye güvenilir.
// clientIP: X-Real-IP is trusted only when the connection comes from nginx on 127.0.0.1.
func clientIP(r *http.Request) string {
	host, _, _ := net.SplitHostPort(r.RemoteAddr)
	if ip := net.ParseIP(host); ip != nil && ip.IsLoopback() {
		if x := r.Header.Get("X-Real-IP"); x != "" {
			return x
		}
	}
	return host
}

// post: veri değiştiren isteklere CSRF koruması. Kutunun adresine (IP, port, box.lan, captive portal)
// hiç bakılmaz: afette kutuya hangi adresle ulaşıldığı belli olmaz, adres karşılaştırması meşru isteği
// reddedebilir. Koruma üç katman: (1) gövde JSON olmalı; başka bir site JSON gönderirse tarayıcı önce
// OPTIONS sorar, panel CORS izni vermediği için istek hiç gitmez. (2) Tarayıcının kendi bildirdiği
// Sec-Fetch-Site: yalnız "cross-site" reddedilir. (3) Oturum çerezi SameSite=Strict.
//
// post: CSRF protection for data-changing requests. The box's address (IP, port, box.lan, captive portal)
// is never compared: in a disaster you cannot know which address people use, and comparing it could
// reject a legitimate request. Three layers instead: (1) JSON body; a cross-site JSON request needs a
// CORS preflight the panel never grants. (2) The browser's own Sec-Fetch-Site: only "cross-site" is
// refused. (3) SameSite=Strict session cookie.
func (a *app) post(next http.HandlerFunc) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		if !strings.HasPrefix(r.Header.Get("Content-Type"), "application/json") {
			fail(w, http.StatusUnsupportedMediaType, "json_required")
			return
		}
		if r.Header.Get("Sec-Fetch-Site") == "cross-site" {
			fail(w, http.StatusForbidden, "cross_origin")
			return
		}
		r.Body = http.MaxBytesReader(w, r.Body, 64<<10)
		next(w, r)
	}
}

// currentUser: oturum geçerli mi ve şifre oturum açıldıktan sonra değişmedi mi.
// currentUser: is the session valid and was the password not changed after it was opened.
func (a *app) currentUser(r *http.Request) (string, bool) {
	c, err := r.Cookie(cookieName)
	if err != nil {
		return "", false
	}
	s, ok := a.ses.get(c.Value)
	if !ok {
		return "", false
	}
	changed, exists := a.st.changedAt(s.User)
	if !exists || s.Created.Before(changed) {
		a.ses.drop(c.Value)
		return "", false
	}
	return s.User, true
}

func (a *app) auth(next http.HandlerFunc) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		if _, ok := a.currentUser(r); !ok {
			fail(w, http.StatusUnauthorized, "login_required")
			return
		}
		next(w, r)
	}
}

func (a *app) page(w http.ResponseWriter, r *http.Request) {
	b, _ := webFS.ReadFile("web/index.html")
	w.Header().Set("Content-Type", "text/html; charset=utf-8")
	w.Write(b)
}

// ---------------------------------------------------------------- oturum / session

func (a *app) sessionInfo(w http.ResponseWriter, r *http.Request) {
	u, _ := a.currentUser(r)
	writeJSON(w, 200, map[string]any{"setup": !a.st.hasUsers(), "user": u})
}

type credentials struct {
	User     string `json:"user"`
	Password string `json:"password"`
	Code     string `json:"code"`
}

func (a *app) setCookie(w http.ResponseWriter, r *http.Request, user string) {
	http.SetCookie(w, &http.Cookie{
		Name: cookieName, Value: a.ses.create(user), Path: a.cfg.prefix,
		HttpOnly: true, SameSite: http.SameSiteStrictMode, Secure: r.TLS != nil,
		MaxAge: int(sessionTTL.Seconds()),
	})
}

func (a *app) setup(w http.ResponseWriter, r *http.Request) {
	ip := clientIP(r)
	if d := a.lim.blocked(ip); d > 0 {
		failWait(w, d)
		return
	}
	if a.st.hasUsers() {
		fail(w, http.StatusConflict, "setup_done")
		return
	}
	var c credentials
	if err := json.NewDecoder(r.Body).Decode(&c); err != nil {
		fail(w, http.StatusBadRequest, "bad_request")
		return
	}
	code, err := setupCode(a.cfg.data)
	if err != nil || subtle.ConstantTimeCompare([]byte(strings.TrimSpace(c.Code)), []byte(code)) != 1 {
		a.lim.fail(ip)
		fail(w, http.StatusForbidden, "wrong_setup_code")
		return
	}
	if err := a.st.setPassword(c.User, c.Password); err != nil {
		fail(w, http.StatusBadRequest, errCode(err))
		return
	}
	os.Remove(filepath.Join(a.cfg.data, "setup-code"))
	a.lim.ok(ip)
	a.setCookie(w, r, c.User)
	writeJSON(w, 200, map[string]string{"user": c.User})
}

func (a *app) login(w http.ResponseWriter, r *http.Request) {
	ip := clientIP(r)
	if d := a.lim.blocked(ip); d > 0 {
		failWait(w, d)
		return
	}
	var c credentials
	if err := json.NewDecoder(r.Body).Decode(&c); err != nil {
		fail(w, http.StatusBadRequest, "bad_request")
		return
	}
	if !a.st.check(c.User, c.Password) {
		a.lim.fail(ip)
		fail(w, http.StatusUnauthorized, "wrong_login")
		return
	}
	a.lim.ok(ip)
	a.setCookie(w, r, c.User)
	writeJSON(w, 200, map[string]string{"user": c.User})
}

func (a *app) logout(w http.ResponseWriter, r *http.Request) {
	if c, err := r.Cookie(cookieName); err == nil {
		a.ses.drop(c.Value)
	}
	http.SetCookie(w, &http.Cookie{Name: cookieName, Value: "", Path: a.cfg.prefix, MaxAge: -1, HttpOnly: true, SameSite: http.SameSiteStrictMode})
	writeJSON(w, 200, map[string]bool{"ok": true})
}

// ---------------------------------------------------------------- içerik / content

type contentItem struct {
	Folder    string `json:"folder"`
	Prefix    string `json:"prefix"`
	Note      string `json:"note"`
	Installed string `json:"installed,omitempty"`
	Size      int64  `json:"size,omitempty"`
	Lang      string `json:"lang"`
	// Kiwix kataloğundaki en yeni dosya ve kesin boyutu (sizes.json, scripts/catalog-sizes.sh)
	// newest file in the Kiwix catalog and its exact size (sizes.json, scripts/catalog-sizes.sh)
	Latest     string `json:"latest,omitempty"`
	LatestSize int64  `json:"latestSize,omitempty"`
	line       string
}

// langOf ZIM adının ikinci parçasını dil kodu sayar (wikipedia_tr_all_maxi → tr, zimgit-water_en → en,
// solar.lowtechmagazine.com_mul_all → mul); yoksa boş. Panel içeriği buna göre gruplar.
// langOf takes the second part of the ZIM name as the language code (wikipedia_tr_all_maxi → tr,
// zimgit-water_en → en, solar.lowtechmagazine.com_mul_all → mul); empty otherwise. The panel groups by it.
func langOf(prefix string) string {
	parts := strings.Split(prefix, "_")
	if len(parts) < 2 || len(parts[1]) < 2 || len(parts[1]) > 3 {
		return ""
	}
	for _, c := range parts[1] {
		if c < 'a' || c > 'z' {
			return ""
		}
	}
	return parts[1]
}

var zimName = regexp.MustCompile(`^[A-Za-z0-9._-]+\.zim$`)

// readContent config/content.conf'u okur (betikle aynı biçim: klasör, ön ek, # not).
// readContent reads config/content.conf (same format as the script: folder, prefix, # note).
func (a *app) readContent() ([]contentItem, error) {
	f, err := os.Open(filepath.Join(a.cfg.repo, "config", "content.conf"))
	if err != nil {
		return nil, err
	}
	defer f.Close()
	var items []contentItem
	sc := bufio.NewScanner(f)
	for sc.Scan() {
		line := strings.TrimRight(sc.Text(), "\r")
		body, note, _ := strings.Cut(line, "#")
		fields := strings.Fields(body)
		if len(fields) < 2 {
			continue
		}
		items = append(items, contentItem{Folder: fields[0], Prefix: fields[1], Note: strings.TrimSpace(note), Lang: langOf(fields[1]), line: line})
	}
	return items, sc.Err()
}

type zimFile struct {
	Name   string `json:"name"`
	Size   int64  `json:"size"`
	Sha256 bool   `json:"sha256"`
}

func (a *app) zims() []zimFile {
	entries, _ := os.ReadDir(a.cfg.zimDir())
	var out []zimFile
	for _, e := range entries {
		if e.IsDir() || !strings.HasSuffix(e.Name(), ".zim") {
			continue
		}
		fi, err := e.Info()
		if err != nil {
			continue
		}
		_, err = os.Stat(filepath.Join(a.cfg.zimDir(), e.Name()+".sha256"))
		out = append(out, zimFile{Name: e.Name(), Size: fi.Size(), Sha256: err == nil})
	}
	sort.Slice(out, func(i, j int) bool { return out[i].Name < out[j].Name })
	return out
}

func (a *app) status(w http.ResponseWriter, r *http.Request) {
	var st syscall.Statfs_t
	disk := map[string]uint64{}
	if syscall.Statfs(a.cfg.library, &st) == nil {
		disk["total"] = st.Blocks * uint64(st.Bsize)
		disk["free"] = st.Bavail * uint64(st.Bsize)
	}
	zims := a.zims()
	items, err := a.readContent()
	if err != nil {
		fail(w, 500, "content_unreadable")
		return
	}
	for i := range items {
		for _, z := range zims {
			if strings.HasPrefix(z.Name, items[i].Prefix+"_") {
				items[i].Installed, items[i].Size = z.Name, z.Size
			}
		}
	}
	var sizes struct {
		Items map[string]struct {
			File  string `json:"file"`
			Bytes int64  `json:"bytes"`
		} `json:"items"`
	}
	if b, err := os.ReadFile(filepath.Join(a.cfg.library, "www", "html", "home", "sizes.json")); err == nil {
		json.Unmarshal(b, &sizes)
	}
	for i := range items {
		if s, ok := sizes.Items[items[i].Prefix]; ok {
			items[i].Latest, items[i].LatestSize = s.File, s.Bytes
		}
	}
	var services map[string]any
	if b, err := os.ReadFile(filepath.Join(a.cfg.library, "www", "html", "home", "services.json")); err == nil {
		json.Unmarshal(b, &services)
	}
	writeJSON(w, 200, map[string]any{
		"checked":  time.Now().Format(time.RFC3339),
		"disk":     disk,
		"zims":     zims,
		"content":  items,
		"services": services,
	})
}

func (a *app) jobStatus(w http.ResponseWriter, r *http.Request) { writeJSON(w, 200, a.work.state()) }

func (a *app) script(name string) string { return filepath.Join(a.cfg.repo, "scripts", name) }

// download yalnız content.conf'taki satırları seçtirir; kullanıcıdan gelen metin betiğe gitmez.
// download only lets you pick lines from content.conf; no user-supplied text reaches the script.
func (a *app) download(w http.ResponseWriter, r *http.Request) {
	var req struct {
		Prefixes []string `json:"prefixes"`
	}
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil || len(req.Prefixes) == 0 {
		fail(w, http.StatusBadRequest, "choose_content")
		return
	}
	items, err := a.readContent()
	if err != nil {
		fail(w, 500, "content_unreadable")
		return
	}
	want := map[string]bool{}
	for _, p := range req.Prefixes {
		want[p] = true
	}
	var lines []string
	for _, it := range items {
		if want[it.Prefix] {
			lines = append(lines, it.line)
		}
	}
	if len(lines) != len(want) {
		fail(w, http.StatusBadRequest, "not_in_list")
		return
	}
	tmp, err := os.CreateTemp(a.cfg.data, "secim-*.conf")
	if err != nil {
		fail(w, 500, "server_error")
		return
	}
	tmp.WriteString(strings.Join(lines, "\n") + "\n")
	tmp.Close()
	if err := a.work.startItems("download", req.Prefixes, func() { os.Remove(tmp.Name()) }, "bash", a.script("download-content.sh"), tmp.Name()); err != nil {
		os.Remove(tmp.Name())
		fail(w, http.StatusConflict, errCode(err))
		return
	}
	writeJSON(w, 202, map[string]bool{"started": true})
}

// verify gövdesiz ya da {} ile tüm ZIM'leri, {"files": [...]} ile yalnız seçilenleri doğrular.
// Dosya adları ZIM adı kuralına uymalı ve klasörde olmalı; betiğe yalnız tam yollar gider.
// verify checks every ZIM with an empty body or {}, only the chosen ones with {"files": [...]}.
// File names must match the ZIM name rule and exist; only full paths reach the script.
func (a *app) verify(w http.ResponseWriter, r *http.Request) {
	var req struct {
		Files *[]string `json:"files"`
	}
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil && err != io.EOF {
		fail(w, http.StatusBadRequest, "bad_request")
		return
	}
	argv := []string{"bash", a.script("verify-content.sh"), a.cfg.zimDir()}
	if req.Files != nil {
		if len(*req.Files) == 0 {
			fail(w, http.StatusBadRequest, "choose_content")
			return
		}
		seen := map[string]bool{}
		var paths []string
		for _, f := range *req.Files {
			if !zimName.MatchString(f) {
				fail(w, http.StatusBadRequest, "invalid_file")
				return
			}
			p := filepath.Join(a.cfg.zimDir(), f)
			if _, err := os.Stat(p); err != nil {
				fail(w, http.StatusNotFound, "file_not_found")
				return
			}
			if !seen[p] {
				seen[p] = true
				paths = append(paths, p)
			}
		}
		// Betik tek dosya ya da klasör alır; seçilenler tek tek doğrulanır, biri bozuksa iş hata koduyla biter.
		// The script takes one file or a directory; each chosen file is checked, the job fails if any is bad.
		argv = append([]string{"bash", "-c", `rc=0; for f; do bash "$0" "$f" || rc=1; done; exit $rc`, a.script("verify-content.sh")}, paths...)
	}
	if err := a.work.start("verify", nil, argv...); err != nil {
		fail(w, http.StatusConflict, errCode(err))
		return
	}
	writeJSON(w, 202, map[string]bool{"started": true})
}

// remove silmeden önce oturumdaki kullanıcının şifresini yeniden ister; şifre sunucuda doğrulanır,
// yanlış denemeler giriş ile aynı sınıra takılır. Tek dosya ("file") ya da seçilenler ("files") silinir;
// biri bile geçersiz ya da yoksa hiçbiri silinmez. Kiwix kütüphanesi sonunda bir kez yenilenir.
// remove asks for the logged-in user's password again before deleting; it is checked on the server
// and wrong attempts count towards the same limit as logins. Deletes one file ("file") or the selected
// ones ("files"); if any is invalid or missing, none is deleted. The Kiwix library is rebuilt once at the end.
func (a *app) remove(w http.ResponseWriter, r *http.Request) {
	var req struct {
		File     string   `json:"file"`
		Files    []string `json:"files"`
		Password string   `json:"password"`
	}
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		fail(w, http.StatusBadRequest, "bad_request")
		return
	}
	names := req.Files
	if req.File != "" {
		names = append([]string{req.File}, names...)
	}
	if len(names) == 0 {
		fail(w, http.StatusBadRequest, "invalid_file")
		return
	}
	seen := map[string]bool{}
	var files []string
	for _, f := range names {
		if !zimName.MatchString(f) {
			fail(w, http.StatusBadRequest, "invalid_file")
			return
		}
		if !seen[f] {
			seen[f] = true
			files = append(files, f)
		}
	}
	ip := clientIP(r)
	if d := a.lim.blocked(ip); d > 0 {
		failWait(w, d)
		return
	}
	user, _ := a.currentUser(r)
	if req.Password == "" || !a.st.check(user, req.Password) {
		a.lim.fail(ip)
		fail(w, http.StatusForbidden, "wrong_password")
		return
	}
	a.lim.ok(ip)
	if a.work.state().Running {
		fail(w, http.StatusConflict, "busy")
		return
	}
	for _, f := range files {
		if _, err := os.Stat(filepath.Join(a.cfg.zimDir(), f)); err != nil {
			fail(w, http.StatusNotFound, "file_not_found")
			return
		}
	}
	removed := []string{}
	var rmErr error
	for _, f := range files {
		p := filepath.Join(a.cfg.zimDir(), f)
		if rmErr = os.Remove(p); rmErr != nil {
			break
		}
		os.Remove(p + ".sha256")
		removed = append(removed, f)
	}
	if len(removed) > 0 {
		lib := env("KIWIX_LIB_CMD", "iiab-make-kiwix-lib")
		if path, err := exec.LookPath(lib); err == nil {
			a.work.start("library", nil, path)
		}
	}
	if rmErr != nil {
		fail(w, 500, "server_error")
		return
	}
	writeJSON(w, 200, map[string][]string{"removed": removed})
}

func (a *app) stopJob(w http.ResponseWriter, r *http.Request) {
	writeJSON(w, 200, map[string]bool{"stopped": a.work.stop()})
}

// errCode bilinen hataları sabit koda çevirir. / maps known errors to fixed codes.
func errCode(err error) string {
	switch err {
	case errBusy:
		return "busy"
	case errInvalidName:
		return "invalid_name"
	case errShortPassword:
		return "short_password"
	}
	return "server_error"
}
