package main

import (
	"net/http"
	"net/http/httptest"
	"path/filepath"
	"testing"
	"time"
)

// Oturum yeniden başlatmada kalmalı; şifre değişince (başka süreçten bile) kapanmalı.
// A session must survive a restart and end when the password changes (even from another process).
func TestSessionPersistsAndPasswordChangeEndsIt(t *testing.T) {
	data := t.TempDir()
	users := filepath.Join(data, "users.json")
	st := &store{path: users}
	if err := st.setPassword("deneme", "deneme-sifre-123"); err != nil {
		t.Fatal(err)
	}
	time.Sleep(10 * time.Millisecond)
	a := newApp(config{prefix: "/admin", data: data, library: data}, st)
	tok := a.ses.create("deneme")
	req := func(app *app) bool {
		r := httptest.NewRequest("GET", "/admin/api/session", nil)
		r.AddCookie(&http.Cookie{Name: cookieName, Value: tok})
		_, ok := app.currentUser(r)
		return ok
	}
	if !req(a) {
		t.Fatal("yeni oturum geçersiz / new session invalid")
	}

	// "Yeniden başlatma": aynı dosyalardan yeni süreç / "restart": new process from the same files
	st2 := &store{path: users}
	st2.load()
	b := newApp(config{prefix: "/admin", data: data, library: data}, st2)
	if !req(b) {
		t.Fatal("yeniden başlatmada oturum kayboldu / session lost on restart")
	}

	// Başka süreç (CLI) şifreyi değiştirir / another process (CLI) changes the password
	time.Sleep(20 * time.Millisecond)
	cli := &store{path: users}
	cli.load()
	if err := cli.setPassword("deneme", "yeni-sifre-12345"); err != nil {
		t.Fatal(err)
	}
	if req(b) {
		t.Fatal("şifre değişince oturum kapanmadı / session survived a password change")
	}
	if !b.st.check("deneme", "yeni-sifre-12345") {
		t.Fatal("çalışan panel yeni şifreyi görmedi / running panel did not pick up the new password")
	}
}
