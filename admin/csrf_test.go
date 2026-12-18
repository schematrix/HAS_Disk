package main

import (
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
)

// Kutuya hangi adresle ulaşılırsa ulaşılsın (IP, port, box.lan) aynı sayfadan gelen istek kabul edilmeli;
// yalnız başka siteden gelen ya da JSON olmayan istek reddedilmeli.
// Whatever address the box is reached at (IP, port, box.lan), a same-page request must pass;
// only cross-site or non-JSON requests are refused.
func TestPostGuard(t *testing.T) {
	a := &app{}
	ok := a.post(func(w http.ResponseWriter, r *http.Request) { w.WriteHeader(204) })
	cases := []struct {
		name, host, origin, site, ctype string
		want                            int
	}{
		{"port farkı (nginx Host'u portsuz geçirir)", "127.0.0.1", "http://127.0.0.1:18081", "same-origin", "application/json", 204},
		{"box.lan", "box.lan", "http://box.lan", "same-origin", "application/json", 204},
		{"IP değişmiş / changed IP", "10.10.10.10", "http://192.168.4.1", "same-origin", "application/json", 204},
		{"eski tarayıcı, başlık yok / no fetch metadata", "10.10.10.10", "", "", "application/json", 204},
		{"aynı site alt alan / same-site", "box.lan", "http://harita.box.lan", "same-site", "application/json", 204},
		{"başka site / cross-site", "box.lan", "http://evil.example", "cross-site", "application/json", 403},
		{"form gönderimi / form post", "box.lan", "http://evil.example", "", "application/x-www-form-urlencoded", 415},
		{"text/plain", "box.lan", "", "", "text/plain", 415},
	}
	for _, c := range cases {
		r := httptest.NewRequest("POST", "http://"+c.host+"/admin/api/login", strings.NewReader("{}"))
		r.Host = c.host
		r.Header.Set("Content-Type", c.ctype)
		if c.origin != "" {
			r.Header.Set("Origin", c.origin)
		}
		if c.site != "" {
			r.Header.Set("Sec-Fetch-Site", c.site)
		}
		w := httptest.NewRecorder()
		ok(w, r)
		if w.Code != c.want {
			t.Errorf("%s: %d, beklenen / want %d", c.name, w.Code, c.want)
		}
	}
}
