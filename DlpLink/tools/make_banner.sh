#!/bin/bash
# make_banner.sh -- banner.png + jingle.wav -> $OUT/banner.bnr  (il banner della schermata alta della HOME: il modello 3D con la musica)
# E' lo STESSO banner che make_3dslink_cia.sh mette nel CIA dell'app (stessi file, stesso bannertool, uscita deterministica): build_all.sh lo copia in
# AzaharLink/ConfigApp/data/banner.bin PRIMA dell'app, e il compositore lo mette nell'ExeFS di ogni figlio Download Play che prepara (dlp_guest_compose.cpp):
# in HOME il figlio ha la faccia di 3DS Link sulla schermata alta. Dopo il CIA dell'app build_all.sh controlla che i due siano byte per byte lo stesso.
. "$(dirname "$0")/common.sh"
need "$BANNER_DIR/banner.png" "il banner (ConfigApp/banner/make_banner.py)"; need "$BANNER_DIR/jingle.wav" "la musica del banner (ConfigApp/banner/make_banner.py)"
mkdir -p "$OUT"
if [ ! -x "$BANNERTOOL" ]; then
  OUT="$(dirname "$BANNERTOOL")" bash "$TOOLS/bannertool/build.sh" >/dev/null
fi
need "$BANNERTOOL" "bannertool non e' stato compilato (DlpLink/tools/bannertool/build.sh)"
rm -f "$OUT/banner.bnr"
"$BANNERTOOL" makebanner -i "$BANNER_DIR/banner.png" -a "$BANNER_DIR/jingle.wav" -o "$OUT/banner.bnr" >/dev/null
need "$OUT/banner.bnr" "bannertool non ha prodotto il banner"
[ "$(head -c 4 "$OUT/banner.bnr")" = "CBMD" ] || { echo "il banner non comincia con CBMD" >&2; exit 1; }
echo "OK: $OUT/banner.bnr  ($(stat -c %s "$OUT/banner.bnr") byte, sha256 $(sha256sum "$OUT/banner.bnr" | cut -c1-16))"
