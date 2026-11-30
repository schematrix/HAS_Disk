package main

import (
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// Dil kodu ZIM adının ikinci parçasından / the language code comes from the second part of the ZIM name.
func TestLangOf(t *testing.T) {
	cases := map[string]string{
		"wikipedia_tr_all_maxi":             "tr",
		"zimgit-water_en":                   "en",
		"solar.lowtechmagazine.com_mul_all": "mul",
		"irp.fas.org_en_military-medicine":  "en",
		"ifixit_tr_all":                     "tr",
		"tekparca":                          "",
		"x_TR_all":                          "",
		"x_toolong_all":                     "",
	}
	for in, want := range cases {
		if got := langOf(in); got != want {
			t.Errorf("langOf(%q) = %q, beklenen / want %q", in, got, want)
		}
	}
}

// Seçili doğrulama: geçersiz ya da olmayan dosya betiğe gitmeden reddedilir.
// Selective verify: invalid or missing files are rejected before the script runs.
func TestVerifyFilesValidated(t *testing.T) {
	lib := t.TempDir()
	zdir := filepath.Join(lib, "zims", "content")
	os.MkdirAll(zdir, 0o755)
	os.WriteFile(filepath.Join(zdir, "var_2026-01.zim"), []byte("x"), 0o644)

	st := &store{path: filepath.Join(t.TempDir(), "users.json")}
	if err := st.setPassword("deneme", "deneme-sifre-123"); err != nil {
		t.Fatal(err)
	}
	a := newApp(config{prefix: "/admin", data: t.TempDir(), library: lib}, st)
	h := a.routes()
	tok := a.ses.create("deneme")

	verify := func(body string) (int, string) {
		r := httptest.NewRequest("POST", "/admin/api/verify", strings.NewReader(body))
		r.Header.Set("Content-Type", "application/json")
		r.AddCookie(&http.Cookie{Name: cookieName, Value: tok})
		w := httptest.NewRecorder()
		h.ServeHTTP(w, r)
		return w.Code, w.Body.String()
	}
	for body, want := range map[string]string{
		`{"files":[]}`:                            "choose_content",
		`{"files":["../users.json"]}`:             "invalid_file",
		`{"files":["../../has-admin/x.zim"]}`:     "invalid_file",
		`{"files":["var_2026-01.zim","yok.zim"]}`: "file_not_found",
		`{bozuk`: "bad_request",
	} {
		if _, b := verify(body); !strings.Contains(b, `"error_code":"`+want+`"`) {
			t.Errorf("%s → %s, beklenen / want %s", body, b, want)
		}
	}
}
