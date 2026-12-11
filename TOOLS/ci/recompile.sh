#!/bin/sh
# recompile.sh — modul God of War Collection (PCSA00126) terdekripsi → kode C siap build.
# Pakai: TOOLS/ci/recompile.sh <folder_dump> <folder_kerja> <folder_vita-headers>
#   <folder_dump>: eboot.elf (launcher), gow1.elf, gow2.elf, libc.elf, libfios2.elf
#   Hasil di <folder_kerja>/gen adalah turunan kode game: jangan di-commit atau diunggah ke tempat publik.
#
# Semua modul di dump berbasis 0x81000000 (belum dimuat), jadi dipindah ke alamat sendiri (--base).
# Runtime (rt_host.c) memuat berkas yang sama lalu menerapkan relokasi ke alamat ini.
#   libc      0x80100000   (SceLibc, cadangan untuk HLE)
#   libfios2  0x80200000   (SceLibFios2, LLE)
#   gow1      0x81000000   program 1 (alamat asli)
#   gow2      0x83000000   program 2
#   eboot     0x86000000   program 0: launcher (pilih GOW1.self / GOW2.self lewat sceAppMgrLoadExec)
# libult, libface, libsmart tidak diimpor oleh eboot/gow1/gow2 (dicek dari imports.tsv), jadi tidak dipakai.
set -eu
R=$(cd "$(dirname "$0")/../.." && pwd); DUMP=$1; W=$2; VH=$3
mkdir -p "$W/gen" "$W/in"
for m in libc libfios2 eboot gow1 gow2; do
    [ -f "$DUMP/$m.elf" ] || { echo "tidak ada: $DUMP/$m.elf"; exit 1; }
    cp "$DUMP/$m.elf" "$W/in/$m.elf"
done
base() { case $1 in libc) echo 80100000;; libfios2) echo 80200000;; gow1) echo 81000000;; gow2) echo 83000000;; eboot) echo 86000000;; esac; }
for m in libc libfios2 eboot gow1 gow2; do
    echo "== $m"
    python3 "$R/TOOLS/vita_elf_prep.py" "$W/in/$m.elf" "$W/w_$m" --nid-db "$VH/db" --base "$(base $m)"
    stop=""
    # kode program berakhir di stub import pertama
    case $m in eboot|gow1|gow2) stop="--stop-address=0x$(sort "$W/w_$m/imports.tsv" | head -n 1 | cut -f 1)";; esac
    llvm-objdump -d --triple=thumbv7a-none-eabi --mcpu=cortex-a9 --mattr=+neon,+vfp3,+fp16 $stop "$W/w_$m/linked.elf" > "$W/w_$m/raw.s"
    python3 "$R/TOOLS/recomp/armrecomp.py" "$W/w_$m" "$W/o_$m"
done
# pustaka dulu (urutan module_start), lalu program; prog=N = nomor program (lihat main_boot.c)
python3 "$R/TOOLS/recomp/recomp_link.py" "$W/link" "$W/w_libc:$W/o_libc:fallback:nostart" "$W/w_libfios2:$W/o_libfios2" \
    "$W/w_eboot:$W/o_eboot:prog=0" "$W/w_gow1:$W/o_gow1:prog=1" "$W/w_gow2:$W/o_gow2:prog=2"
cp "$W"/o_*/recomp_*_[0-9]*.c "$W"/link/* "$W/gen/"
