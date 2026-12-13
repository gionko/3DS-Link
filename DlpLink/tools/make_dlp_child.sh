#!/bin/bash
# make_dlp_child.sh -- the REFERENCE child: $OUT/3dslink.cia + AzaharLink.3gx + installer (child.elf) -> $OUT/3dslink-child.cia
#   $OUT/3dslink-child.cia       the child as makerom + finalize_child.py make it (NCCH sealed with the key of zeros, the Access Descriptor of Nintendo)
#   $OUT/3dslink-child.emu.cia   the same BEFORE finalize (NoCrypto): the only one that Azahar can install (`azahar.exe -i`)
# NOT a deliverable (3DS Link is ONE CIA: the app composes the child on the console, AzaharLink/ConfigApp/dlpc, from its own CIA, the plugin and the model of the child it
# carries; DlpLink/docs/COMPOSITORE.md). It is the ORACLE: the composer's test (DlpLink/tests/dlpc_test.c) proves that the composer makes this very file byte for byte, the
# independent verifier (verify_cia.py) judges it, and the emulator pass installs the .emu.cia. It comes after the app (it carries the app's CIA in its RomFS) and after the
# model (make_child_model.sh, which does not need the app); check_chain.sh then proves that the model of THIS child is the model the app carries.
. "$(dirname "$0")/common.sh"
need "$OUT/3dslink.cia" "eseguire prima make_3dslink_cia.sh"; need "$PLUGIN_3GX" "plugin .3gx"
need "$ELF_CHILD" "compilare DlpLink/child"; need "$SMDH_CHILD" "SMDH del figlio"; AD_ARG=wild; if [ "${DLP_AD:-wild}" = file ]; then AD_ARG="$PKG/data/dlpchild_ad.bin"; need "$PKG/data/dlpchild_ad.bin" "DLP_AD=file takes the 1024 bytes of an access descriptor of a Download Play child from your own console (the default, DLP_AD=wild, needs no file)"; fi
# La coppia app + plugin: stessa versione (kVersion = intestazione del .3gx = VERSION). Il plugin e' quello appena costruito (build_all.sh lo copia poi in dist/).
python3 "$TOOLS/check_plugin_pair.py" "$ROOT/AzaharLink/ConfigApp/source/settings.hpp" "$PLUGIN_3GX" "$VERSION"
STAGE="$OUT/child_romfs"; rm -rf "$STAGE"; mkdir -p "$STAGE"
cp "$OUT/3dslink.cia" "$STAGE/3dslink.cia"; cp "$PLUGIN_3GX" "$STAGE/AzaharLink.3gx"
{ echo "version=$VERSION"; echo "version16=$VER16"; echo "tid=00040000$TID_LO"
  for f in 3dslink.cia AzaharLink.3gx; do echo "$f=$(stat -c %s "$STAGE/$f") $(sha256sum "$STAGE/$f" | cut -d' ' -f1)"; done; } > "$STAGE/manifest.txt"
TID="00040001$TID_LO"
# l'app che il figlio installera' e' valida (TMD, NCCH, SVC, icona, ...), con la TID e la versione del pacchetto
python3 "$TOOLS/verify_cia.py" "$STAGE/3dslink.cia" --kind app --tid "00040000$TID_LO" --version "$VER16" --elf "$ELF_LINK" | tail -1
# makerom does not sort the files of the RomFS: it takes them in the order the file system lists the folder, and that order ends up in the RomFS and in every hash above
# it (NTFS lists by name; ext4 by a hash that is not the same on two disks; tmpfs newest first). The composer (dlpc.c) writes ONE order, so the oracle is the same file
# only if makerom reads the files in that order. Found 2026-12-11 on a clean clone built on tmpfs: manifest.txt first, the composer's test said "NOT byte for byte"; on the
# ext4 of the development PC the order had always come out right by chance. So makerom reads a copy of the stage made in /dev/shm (tmpfs lists in creation order or the
# reverse, never by hash): each way is tried and the listing is read back before makerom runs. If no folder lists the three files in the composer's order the build stops
# here, with the reason, and not later in the composer's test.
ROMFS_ORDER="3dslink.cia AzaharLink.3gx manifest.txt"
ROMFS_DIR=""
for base in /dev/shm "${TMPDIR:-/tmp}" "$OUT"; do
  [ -d "$base" ] && [ -w "$base" ] || continue
  d="$(mktemp -d "$base/3dslink-romfs.XXXXXX")" || continue
  for way in "$ROMFS_ORDER" "manifest.txt AzaharLink.3gx 3dslink.cia"; do
    rm -f "$d"/*
    for f in $way; do cp "$STAGE/$f" "$d/$f"; done
    if [ "$(python3 -c 'import os,sys; print(" ".join(os.listdir(sys.argv[1])))' "$d")" = "$ROMFS_ORDER" ]; then ROMFS_DIR="$d"; break 2; fi
  done
  rm -rf "$d"
done
[ -n "$ROMFS_DIR" ] || { echo "ERROR: no folder lists the three files in the composer's order ($ROMFS_ORDER): makerom would put them in another order and the child could not be the same file as the composed one" >&2; exit 1; }
trap 'rm -rf "$ROMFS_DIR"' EXIT
rm -f "$OUT/3dslink-child.cia" "$OUT/3dslink-child.emu.cia"
"$MAKEROM" -f cia -o "$OUT/3dslink-child.cia" -target t -exefslogo -desc dlpchild:1 -elf "$ELF_CHILD" -rsf "$PKG/rsf/dlpchild.rsf" \
  -icon "$SMDH_CHILD" -ver "$VER16" -DCHILD_TITLE="$CHILD_TITLE" -DCHILD_PRODUCT_CODE="$CHILD_PRODUCT_CODE" \
  -DCHILD_UNIQUE_ID="$UNIQUE_ID" -DCHILD_ROMFS="$ROMFS_DIR" 2>&1 | { grep -v "could not be loaded" || true; }
need "$OUT/3dslink-child.cia" "makerom non ha prodotto il file"
cp "$OUT/3dslink-child.cia" "$OUT/3dslink-child.emu.cia"
python3 "$TOOLS/version.py" patch "$OUT/3dslink-child.emu.cia"      # la copia per Azahar ha la stessa versione
python3 "$TOOLS/verify_cia.py" "$OUT/3dslink-child.emu.cia" --kind child --emu --tid "$TID" --version "$VER16" --romfs-dir "$STAGE" \
  --expect-strings "$CHILD_NAME" "$CHILD_DESC" "$CHILD_AUTHOR" | tail -1
python3 "$TOOLS/finalize_child.py" "$OUT/3dslink-child.cia" --ad "$AD_ARG" --version "$VER16"
python3 "$TOOLS/verify_cia.py" "$OUT/3dslink-child.cia" --kind child --tid "$TID" --version "$VER16" --romfs-dir "$STAGE" --elf "$ELF_CHILD" \
  --expect-strings "$CHILD_NAME" "$CHILD_DESC" "$CHILD_AUTHOR"
# (The trap of the Download Play client's cache - same version, other contents: the client starts the OLD copy - is not here any more: what a version stands for is the
# app's CIA, the plugin and the model, and version.py guard looks at those three, in check_chain.sh. This child is not handed out.)
echo "OK: $OUT/3dslink-child.cia ($(stat -c %s "$OUT/3dslink-child.cia") byte, versione $VERSION = $VER16, Title ID $TID): il riferimento dei test, non si consegna"
