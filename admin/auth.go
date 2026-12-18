package main

// Kullanıcılar, şifreler, oturumlar ve giriş denemesi sınırı.
// Users, passwords, sessions and login attempt limits.

import (
	"crypto/pbkdf2"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"encoding/base32"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"
)

// PBKDF2-SHA256; yineleme sayısı OWASP önerisine göre. / iteration count per the OWASP recommendation.
const pbkdf2Iter = 600_000

type user struct {
	Name string `json:"name"`
	Salt string `json:"salt"`
	Hash string `json:"hash"`
	Iter int    `json:"iter"`
	// Şifrenin son değiştiği an; bundan önce açılmış oturumlar geçersiz. / last password change; older sessions are invalid.
	Changed time.Time `json:"changed"`
}

type store struct {
	mu    sync.Mutex
	path  string
	mtime time.Time
	Users []user `json:"users"`
}

func (s *store) load() error {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.loadLocked()
}

func (s *store) loadLocked() error {
	fi, err := os.Stat(s.path)
	if errors.Is(err, os.ErrNotExist) {
		return nil
	}
	if err != nil {
		return err
	}
	b, err := os.ReadFile(s.path)
	if err != nil {
		return err
	}
	var fresh store
	if err := json.Unmarshal(b, &fresh); err != nil {
		return err
	}
	s.Users, s.mtime = fresh.Users, fi.ModTime()
	return nil
}

// refreshLocked dosyayı her seferinde yeniden okur (birkaç yüz bayt): başka süreçten yapılan değişiklik
// (ör. has-admin reset-password) panel yeniden başlamadan geçerli olur. Değişiklik zamanına güvenilmez;
// FAT/exFAT gibi dosya sistemlerinde 2 saniyelik çözünürlük değişikliği gizleyebilir.
// refreshLocked re-reads the file every time (a few hundred bytes), so a change from another process
// (e.g. has-admin reset-password) applies without restarting the panel. Modification times are not
// trusted: FAT/exFAT's 2-second resolution could hide a change.
func (s *store) refreshLocked() {
	if _, err := os.Stat(s.path); err == nil {
		s.loadLocked()
	}
}

func (s *store) saveLocked() error {
	b, err := json.MarshalIndent(s, "", "  ")
	if err != nil {
		return err
	}
	tmp := s.path + ".tmp"
	if err := os.WriteFile(tmp, b, 0o600); err != nil {
		return err
	}
	if err := os.Rename(tmp, s.path); err != nil {
		return err
	}
	if fi, err := os.Stat(s.path); err == nil {
		s.mtime = fi.ModTime()
	}
	return nil
}

func (s *store) hasUsers() bool {
	s.mu.Lock()
	defer s.mu.Unlock()
	s.refreshLocked()
	return len(s.Users) > 0
}

// changedAt kullanıcının şifresinin son değiştiği an; kullanıcı yoksa ok=false.
// changedAt is when the user's password last changed; ok=false if the user does not exist.
func (s *store) changedAt(name string) (time.Time, bool) {
	s.mu.Lock()
	defer s.mu.Unlock()
	s.refreshLocked()
	for _, u := range s.Users {
		if u.Name == name {
			return u.Changed, true
		}
	}
	return time.Time{}, false
}

func hashPassword(pw string, salt []byte, iter int) ([]byte, error) {
	return pbkdf2.Key(sha256.New, pw, salt, iter, 32)
}

func validName(n string) bool {
	if len(n) < 2 || len(n) > 32 {
		return false
	}
	for _, r := range n {
		if !(r >= 'a' && r <= 'z' || r >= 'A' && r <= 'Z' || r >= '0' && r <= '9' || r == '-' || r == '_' || r == '.') {
			return false
		}
	}
	return true
}

var (
	errInvalidName   = errors.New("invalid user name: 2-32 characters, letters, digits, . _ -")
	errShortPassword = errors.New("password must be at least 10 characters")
)

// setPassword kullanıcıyı ekler ya da şifresini değiştirir. / adds the user or changes its password.
func (s *store) setPassword(name, pw string) error {
	if !validName(name) {
		return errInvalidName
	}
	if len(pw) < 10 {
		return errShortPassword
	}
	salt := make([]byte, 16)
	if _, err := rand.Read(salt); err != nil {
		return err
	}
	h, err := hashPassword(pw, salt, pbkdf2Iter)
	if err != nil {
		return err
	}
	u := user{Name: name, Salt: base64.StdEncoding.EncodeToString(salt), Hash: base64.StdEncoding.EncodeToString(h),
		Iter: pbkdf2Iter, Changed: time.Now().UTC()}
	s.mu.Lock()
	defer s.mu.Unlock()
	s.refreshLocked()
	for i := range s.Users {
		if s.Users[i].Name == name {
			s.Users[i] = u
			return s.saveLocked()
		}
	}
	s.Users = append(s.Users, u)
	return s.saveLocked()
}

func (s *store) check(name, pw string) bool {
	s.mu.Lock()
	s.refreshLocked()
	var u *user
	for i := range s.Users {
		if s.Users[i].Name == name {
			c := s.Users[i]
			u = &c
		}
	}
	s.mu.Unlock()
	if u == nil {
		// Var olmayan kullanıcıda da aynı süre harcansın / spend the same time for unknown users
		hashPassword(pw, make([]byte, 16), pbkdf2Iter)
		return false
	}
	salt, err1 := base64.StdEncoding.DecodeString(u.Salt)
	want, err2 := base64.StdEncoding.DecodeString(u.Hash)
	if err1 != nil || err2 != nil {
		return false
	}
	got, err := hashPassword(pw, salt, u.Iter)
	return err == nil && subtle.ConstantTimeCompare(got, want) == 1
}

func randomToken(n int) string {
	b := make([]byte, n)
	if _, err := rand.Read(b); err != nil {
		panic(err)
	}
	return base64.RawURLEncoding.EncodeToString(b)
}

// randomPassword okunması kolay, 20 karakterlik şifre. / easy to read, 20-character password.
func randomPassword() string {
	b := make([]byte, 15)
	if _, err := rand.Read(b); err != nil {
		panic(err)
	}
	s := strings.ToLower(base32.StdEncoding.WithPadding(base32.NoPadding).EncodeToString(b))
	return s[0:5] + "-" + s[5:10] + "-" + s[10:15] + "-" + s[15:20]
}

// setupCode ilk kurulum kodunu dosyadan okur, yoksa üretir. Kodu bilen kişi ilk kullanıcıyı oluşturur;
// Wi-Fi'a bağlanan herkes değil. / reads the first-run setup code, creating it if missing. Whoever knows
// the code creates the first user, not just anyone on the Wi-Fi.
func setupCode(dir string) (string, error) {
	p := filepath.Join(dir, "setup-code")
	if b, err := os.ReadFile(p); err == nil && len(strings.TrimSpace(string(b))) > 0 {
		return strings.TrimSpace(string(b)), nil
	}
	code := randomPassword()[:11]
	return code, os.WriteFile(p, []byte(code+"\n"), 0o600)
}

// ---------------------------------------------------------------- oturumlar / sessions

// Oturumlar kutuda dosyada tutulur (sessions.json, 0600): kutu ya da konteyner yeniden başlayınca
// oturum kapanmaz. Dosyada çerezdeki anahtar değil, SHA-256 özeti durur; dosyayı okuyan oturum çalamaz.
// Şifre değişince (panelden ya da has-admin reset-password ile) o kullanıcının eski oturumları geçersiz olur.
//
// Sessions are kept on the box in a file (sessions.json, 0600), so they survive a restart of the box or
// container. The file holds the SHA-256 of the cookie token, not the token, so reading it does not let
// anyone take over a session. Changing a password (in the panel or with has-admin reset-password)
// invalidates that user's older sessions.
type sessions struct {
	mu   sync.Mutex
	path string
	m    map[string]session
}

type session struct {
	User    string    `json:"user"`
	Created time.Time `json:"created"`
	Expires time.Time `json:"expires"`
}

const sessionTTL = 12 * time.Hour

func tokenKey(t string) string {
	h := sha256.Sum256([]byte(t))
	return hex.EncodeToString(h[:])
}

func newSessions(path string) *sessions {
	s := &sessions{path: path, m: map[string]session{}}
	if path != "" {
		if b, err := os.ReadFile(path); err == nil {
			json.Unmarshal(b, &s.m)
		}
	}
	return s
}

func (s *sessions) saveLocked() {
	if s.path == "" {
		return
	}
	now := time.Now()
	for k, v := range s.m {
		if now.After(v.Expires) {
			delete(s.m, k)
		}
	}
	b, err := json.Marshal(s.m)
	if err != nil {
		return
	}
	tmp := s.path + ".tmp"
	if os.WriteFile(tmp, b, 0o600) == nil {
		os.Rename(tmp, s.path)
	}
}

func (s *sessions) create(user string) string {
	t := randomToken(32)
	s.mu.Lock()
	defer s.mu.Unlock()
	now := time.Now().UTC()
	s.m[tokenKey(t)] = session{User: user, Created: now, Expires: now.Add(sessionTTL)}
	s.saveLocked()
	return t
}

func (s *sessions) get(t string) (session, bool) {
	s.mu.Lock()
	defer s.mu.Unlock()
	k := tokenKey(t)
	v, ok := s.m[k]
	if !ok || time.Now().After(v.Expires) {
		if ok {
			delete(s.m, k)
			s.saveLocked()
		}
		return session{}, false
	}
	return v, true
}

func (s *sessions) drop(t string) {
	s.mu.Lock()
	defer s.mu.Unlock()
	delete(s.m, tokenKey(t))
	s.saveLocked()
}

// ---------------------------------------------------------------- giriş sınırı / login limit

// Aynı adresten 5 hatalı denemeden sonra bekleme süresi her seferinde iki katına çıkar (en çok 15 dk).
// After 5 failed attempts from one address the wait doubles each time (at most 15 min).
type limiter struct {
	mu sync.Mutex
	m  map[string]*attempts
}

type attempts struct {
	fails int
	until time.Time
}

func (l *limiter) blocked(ip string) time.Duration {
	l.mu.Lock()
	defer l.mu.Unlock()
	if a, ok := l.m[ip]; ok && time.Now().Before(a.until) {
		return time.Until(a.until).Round(time.Second)
	}
	return 0
}

func (l *limiter) fail(ip string) {
	l.mu.Lock()
	defer l.mu.Unlock()
	a, ok := l.m[ip]
	if !ok {
		a = &attempts{}
		l.m[ip] = a
	}
	a.fails++
	if a.fails >= 5 {
		d := time.Minute << min(a.fails-5, 4)
		if d > 15*time.Minute {
			d = 15 * time.Minute
		}
		a.until = time.Now().Add(d)
	}
}

func (l *limiter) ok(ip string) {
	l.mu.Lock()
	defer l.mu.Unlock()
	delete(l.m, ip)
}
