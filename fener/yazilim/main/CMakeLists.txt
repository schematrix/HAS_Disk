# REQUIRES bilerek yok: main bileşeni her bileşene bağlanır; RadioLib'in adı (kayıttan ya da yerelden) fark etmez.
# No REQUIRES on purpose: main then depends on every component, whatever RadioLib is called.
set(cekirdek "${CMAKE_CURRENT_LIST_DIR}/../../cekirdek")
if(NOT DEFINED FENER_CEKIRDEK_KAYNAK)
  set(FENER_CEKIRDEK_KAYNAK "${cekirdek}")
endif()
if(NOT DEFINED FENER_SAYFA)
  set(FENER_SAYFA "${CMAKE_CURRENT_LIST_DIR}/../sayfa/index.html")
endif()
set(FENER_ACIL "${CMAKE_CURRENT_LIST_DIR}/../../../www/home/acil.html")

file(GLOB cekirdek_kaynaklari "${FENER_CEKIRDEK_KAYNAK}/*.cpp")

idf_component_register(
  SRCS "main.cpp" "radyo.cpp" "ag.cpp" "donanim.cpp" "ekran.cpp" ${cekirdek_kaynaklari}
  INCLUDE_DIRS "." "${cekirdek}")

# Sayfaları derlerken sıkıştırıp flaşa göm / gzip the pages at build time and embed them
idf_build_get_property(python PYTHON)
function(fener_sayfa kaynak ad)
  if(NOT EXISTS "${kaynak}")
    message(FATAL_ERROR "Sayfa yok / page missing: ${kaynak}")
  endif()
  set(cikti "${CMAKE_CURRENT_BINARY_DIR}/${ad}.gz")
  add_custom_command(OUTPUT "${cikti}"
    COMMAND ${python} "${COMPONENT_DIR}/sikistir.py" "${kaynak}" "${cikti}"
    DEPENDS "${kaynak}" "${COMPONENT_DIR}/sikistir.py" VERBATIM)
  add_custom_target(${ad}_gz DEPENDS "${cikti}")
  target_add_binary_data(${COMPONENT_LIB} "${cikti}" BINARY DEPENDS ${ad}_gz)
endfunction()
fener_sayfa("${FENER_SAYFA}" index)
fener_sayfa("${FENER_ACIL}" acil)
