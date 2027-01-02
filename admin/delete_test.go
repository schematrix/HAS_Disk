package main

import (
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// Silme, oturumdaki kullanıcının şifresi doğru değilse yapılmamalı.
// Delete must not happen unless the logged-in user's password is correct.
func TestDeleteNeedsPassword(t *testing.T) {
	lib := t.TempDir()
	zdir := filepath.Join(lib, "zims", "content")
	os.MkdirAll(zdir, 0o755)
	zim := filepath.Join(zdir, "test_2026-01.zim")
	os.WriteFile(zim, []byte("x"), 0o644)
	t.Setenv("KIWIX_LIB_CMD", "true")

	st := &store{path: filepath.Join(t.TempDir(), "users.json")}
	if err := st.setPassword("deneme", "deneme-sifre-123"); err != nil {
		t.Fatal(err)
	}
	a := newApp(config{prefix: "/admin", data: t.TempDir(), library: lib}, st)
	h := a.routes()
	tok := a.ses.create("deneme")

	del := func(body string) int {
		r := httptest.NewRequest("POST", "/admin/api/delete", strings.NewReader(body))
		r.Header.Set("Content-Type", "application/json")
		r.AddCookie(&http.Cookie{Name: cookieName, Value: tok})
		w := httptest.NewRecorder()
		h.ServeHTTP(w, r)
		return w.Code
	}
	if c := del(`{"file":"test_2026-01.zim"}`); c != http.StatusForbidden {
		t.Fatalf("şifresiz / no password: %d", c)
	}
	if c := del(`{"file":"test_2026-01.zim","password":"yanlis-sifre-12"}`); c != http.StatusForbidden {
		t.Fatalf("yanlış şifre / wrong password: %d", c)
	}
	if _, err := os.Stat(zim); err != nil {
		t.Fatal("dosya şifre doğrulanmadan silindi / file deleted without a valid password")
	}
	if c := del(`{"file":"test_2026-01.zim","password":"deneme-sifre-123"}`); c != http.StatusOK {
		t.Fatalf("doğru şifre / correct password: %d", c)
	}
	if _, err := os.Stat(zim); !os.IsNotExist(err) {
		t.Fatal("doğru şifreyle silinmedi / not deleted with the correct password")
	}
}

// Seçilenleri silme: tek şifreyle hepsi silinir; biri yoksa ya da adı geçersizse hiçbiri silinmez.
// Deleting the selection: one password deletes all; if one is missing or invalid, none is deleted.
func TestDeleteSelected(t *testing.T) {
	lib := t.TempDir()
	zdir := filepath.Join(lib, "zims", "content")
	os.MkdirAll(zdir, 0o755)
	a1, a2 := filepath.Join(zdir, "a_2026-01.zim"), filepath.Join(zdir, "b_2026-01.zim")
	for _, f := range []string{a1, a1 + ".sha256", a2} {
		os.WriteFile(f, []byte("x"), 0o644)
	}
	t.Setenv("KIWIX_LIB_CMD", "true")

	st := &store{path: filepath.Join(t.TempDir(), "users.json")}
	if err := st.setPassword("deneme", "deneme-sifre-123"); err != nil {
		t.Fatal(err)
	}
	a := newApp(config{prefix: "/admin", data: t.TempDir(), library: lib}, st)
	h := a.routes()
	tok := a.ses.create("deneme")
	del := func(body string) (int, string) {
		r := httptest.NewRequest("POST", "/admin/api/delete", strings.NewReader(body))
		r.Header.Set("Content-Type", "application/json")
		r.AddCookie(&http.Cookie{Name: cookieName, Value: tok})
		w := httptest.NewRecorder()
		h.ServeHTTP(w, r)
		return w.Code, w.Body.String()
	}
	exists := func(p string) bool { _, err := os.Stat(p); return err == nil }

	if c, _ := del(`{"files":["a_2026-01.zim","b_2026-01.zim"],"password":"yanlis-sifre-12"}`); c != http.StatusForbidden {
		t.Fatalf("yanlış şifre / wrong password: %d", c)
	}
	if c, _ := del(`{"files":["a_2026-01.zim","yok_2026-01.zim"],"password":"deneme-sifre-123"}`); c != http.StatusNotFound {
		t.Fatalf("olmayan dosya / missing file: %d", c)
	}
	if c, _ := del(`{"files":["a_2026-01.zim","../users.json"],"password":"deneme-sifre-123"}`); c != http.StatusBadRequest {
		t.Fatalf("geçersiz ad / invalid name: %d", c)
	}
	if c, _ := del(`{"files":[],"password":"deneme-sifre-123"}`); c != http.StatusBadRequest {
		t.Fatalf("boş seçim / empty selection: %d", c)
	}
	if !exists(a1) || !exists(a2) {
		t.Fatal("hatalı istekte dosya silindi / a file was deleted by a failed request")
	}
	c, body := del(`{"files":["a_2026-01.zim","b_2026-01.zim","a_2026-01.zim"],"password":"deneme-sifre-123"}`)
	if c != http.StatusOK || !strings.Contains(body, `"removed":["a_2026-01.zim","b_2026-01.zim"]`) {
		t.Fatalf("seçilenleri silme / delete selected: %d %s", c, body)
	}
	if exists(a1) || exists(a1+".sha256") || exists(a2) {
		t.Fatal("seçilenler silinmedi / the selection was not deleted")
	}
}
