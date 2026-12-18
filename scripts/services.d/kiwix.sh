# shellcheck shell=bash disable=SC2034  # services.sh içine alınır / sourced by services.sh
# Kiwix kütüphanesi (Vikipedi ve diğer ZIM'ler) / Kiwix library (Wikipedia and other ZIMs)
# Pi: IIAB'nin kiwix-serve servisi; Docker: imajdaki kiwix-serve. / Pi: IIAB's kiwix-serve service; Docker: kiwix-serve in the image.
label_tr="Kütüphane"; label_en="Library"; url="/home/reader.html#library"
check(){ active kiwix-serve || command -v kiwix-serve; }
