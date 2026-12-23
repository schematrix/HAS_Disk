// Türkçe harfleri ASCII'ye indirger (SSID ve OLED için) / fold Turkish letters to ASCII, for SSID and OLED
#pragma once
#include <string>

inline std::string ascii_katla(const std::string& s) {
  static const struct {
    const char* utf8;
    char ascii;
  } TABLO[] = {{"ç", 'c'}, {"Ç", 'C'}, {"ğ", 'g'}, {"Ğ", 'G'}, {"ı", 'i'}, {"İ", 'I'}, {"ö", 'o'},
               {"Ö", 'O'}, {"ş", 's'}, {"Ş", 'S'}, {"ü", 'u'}, {"Ü", 'U'}, {"â", 'a'}, {"Â", 'A'},
               {"î", 'i'}, {"Î", 'I'}, {"û", 'u'}, {"Û", 'U'}};
  std::string r;
  for (size_t i = 0; i < s.size(); i++) {
    const unsigned char c = s[i];
    if (c >= 0x20 && c < 0x7F) {
      r += static_cast<char>(c);
    } else if (c >= 0xC0) {  // çok baytlı harfin başı; devam baytları aşağıda atlanır / lead byte
      char k = '?';
      for (const auto& t : TABLO) {
        if (s.compare(i, 2, t.utf8) == 0) k = t.ascii;
      }
      r += k;
    }
  }
  return r;
}
