package main

import (
	"os"
	"regexp"
	"testing"
)

// Koddaki her hata kodunun İngilizce mesajı ve sayfada iki dilde karşılığı olmalı.
// Every error code used in the code needs an English message and an entry in both page languages.
func TestErrorCodesComplete(t *testing.T) {
	src, _ := os.ReadFile("handlers.go")
	// Sayfa metinleri ortak dosyada / page texts are in the shared file (www/home/has.js, section admin)
	page, err := os.ReadFile("../www/home/has.js")
	if err != nil {
		t.Fatal(err)
	}
	used := map[string]bool{}
	for _, m := range regexp.MustCompile(`fail\(w, [^,]+, "([a-z_]+)"\)`).FindAllStringSubmatch(string(src), -1) {
		used[m[1]] = true
	}
	for _, c := range []string{"busy", "invalid_name", "short_password", "server_error", "too_many_attempts"} {
		used[c] = true
	}
	for c := range used {
		if errorMessages[c] == "" {
			t.Errorf("message yok / missing message: %s", c)
		}
		if n := len(regexp.MustCompile(`\b`+c+`:\s*"`).FindAll(page, -1)); n < 2 {
			t.Errorf("sayfada iki dilde yok / not in both page languages: %s (%d)", c, n)
		}
	}
}
