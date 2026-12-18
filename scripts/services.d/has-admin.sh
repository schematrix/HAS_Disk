# shellcheck shell=bash disable=SC2034  # services.sh içine alınır / sourced by services.sh
# HAS yönetim paneli (admin/, has-admin) / HAS admin panel (admin/, has-admin)
label_tr="Yönetim paneli"; label_en="Admin panel"; url="/admin/"
check(){ command -v has-admin; }
