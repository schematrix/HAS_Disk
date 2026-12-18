# shellcheck shell=bash disable=SC2034  # services.sh içine alınır / sourced by services.sh
# IIAB yönetim paneli (iiab-cmdsrv) / IIAB admin console (iiab-cmdsrv)
label_tr="IIAB yönetim paneli"; label_en="IIAB admin console"; url="/admin"
check(){ active iiab-cmdsrv; }
