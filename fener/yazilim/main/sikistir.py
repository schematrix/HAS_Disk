# Derleme adımı / build step: kaynak dosyayı gzip'le (mtime=0: aynı girdi aynı çıktı / reproducible)
import gzip
import sys

with open(sys.argv[1], "rb") as girdi, open(sys.argv[2], "wb") as cikti:
    cikti.write(gzip.compress(girdi.read(), 9, mtime=0))
