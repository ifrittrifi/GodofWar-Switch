# God of War Collection — port PS Vita (PCSA00126) ke Nintendo Switch

Rekompilasi statis ARMv7 → C, HLE sistem Vita, dan perender Vulkan (NVK) lewat SDK dari
[MesaBO2-Switch](https://github.com/ifrittrifi/MesaBO2-Switch). Basis kode: Toukiden-Switch.

**Status: belum teruji di konsol.** Di host x86_64 (tanpa GXM dan tanpa data game) launcher, GoW1, dan GoW2
sudah jalan sampai inisialisasi GXM.

## Isi dump dan alamat modul
Semua modul di dump berbasis 0x81000000, jadi dipindah saat rekompilasi dan saat dimuat (relokasi diterapkan ulang):

| berkas | modul | alamat |
|---|---|---|
| `libc.elf` | SceLibc (cadangan HLE) | 0x80100000 |
| `libfios2.elf` | SceLibFios2 (LLE, termasuk dearchiver PSARC) | 0x80200000 |
| `gow1.elf` | program 1 | 0x81000000 |
| `gow2.elf` | program 2 | 0x83000000 |
| `eboot.elf` | launcher (program 0) | 0x86000000 |

`libult`, `libface`, `libsmart` tidak diimpor siapa pun, jadi tidak dipakai.
Saat aplikasi dibuka muncul menu awal yang meniru launcher asli: latar, logo God of War / God of War II, dan
Credits diambil saat jalan dari `PCSA00126/System.psarc` milik dump sendiri (kredit dari `eboot.elf`), tidak ada
gambar game di NRO. Game yang dipilih langsung dijalankan dalam satu kali jalan, satu NRO. Bila gambar itu tidak ada
dipakai tampilan pengganti (latar `sce_sys/pic0.png`, sampul opsional `sampul/gow1.png`/`gow2.png`, tombol launcher
Vita). Pilihan terakhir diingat di `pilihan_menu.txt`; menu dimatikan dengan `menu_awal=false` di `config.ini`.
Bila memakai launcher Vita, `sceAppMgrLoadExec("app0:GOW1.self")` menyimpan pilihan ke `program_berikutnya.txt`
lalu aplikasi ditutup; saat dibuka lagi game itu langsung berjalan. Font menu: DejaVu (`TOOLS/menu/DEJAVU_LICENSE`);
pratinjau di PC: `TOOLS/menu/preview.c`, `TOOLS/menu/preview_asli.c`.

Cheat di `config.ini`: `regen_health=` dan `regen_magic=` menambah health/magic Kratos tiap 1 detik sebanyak
persen dari nilai maksimum (0.1 sampai 100.0); `0.0` = mati. `unlock_everything=true` membuka kostum, tingkat kesulitan, dan
bonus God of War; di God of War II kostum, tingkat kesulitan, challenge, bonus, dan keenam Urns of Power (diaktifkan dari menu status saat
Bonus Play, sesuai aturan game) (ikut tersimpan ke save saat game menyimpan). `unlimited_red_orb=false` = mati;
angka = jumlah red orb yang dijaga tetap (maks God of War 60000, God of War II 999999). `unlimited_jump=true`:
lompat ganda bisa diulang terus di udara (God of War II).

Saat film (cutscene Bink) berjalan, tombol **+** melewati film (game memakai jalur selesai film normalnya).

## Build (GitHub Actions, repository harus privat)
`dump/PCSA00126boot.zip` berisi modul terdekripsi milik pengguna. Workflow `godofwar-nro` menghasilkan artifact
`GodofWar-Switch` (NRO) dan `build-report`. MesaBO2-Switch harus mengizinkan akses dari repo ini
(Settings → Actions → General → Access).

## Kartu SD
```
/switch/GodofWar-Switch/GodofWar-Switch.nro
/switch/GodofWar-Switch/PCSA00126/     isi folder game (exec/, System/, ...) + eboot.elf, gow1.elf, gow2.elf
/switch/GodofWar-Switch/PCSA00126/sce_module/   libc.elf, libfios2.elf (boleh juga langsung di PCSA00126/)
```
Jalankan lewat *title override* (tahan R saat membuka game). `GodofWar-Switch.log` dan `config.ini` dibuat di
`/switch/GodofWar-Switch/`.

## Kekurangan yang diketahui
- Kontrol (seperti gow-collection-nx): B = ✕, A = ○, Y = □, X = △, L/R = L/R, ZL/ZR = L2/R2, + = Start, − = Select.
  Game dijalankan dalam mode PS TV (`sceKernelIsPSVitaTV` = 1) agar L2/R2 dibaca dari tombol, bukan layar sentuh.
- Fungsi bertanda `[belum pasti]` di `TOOLS/recomp/hle/hle_gow.c` belum dibandingkan dengan Vita asli.

## Aturan data
**Repository ini harus tetap privat:** `dump/` berisi executable game. Jangan memasukkan kunci, firmware, atau aset game lain.

## Lisensi dan asal kode
GPL-2.0 (`LICENSE`). Basis: Toukiden-Switch / SenranEV-Vita; perender dan modul dari Vita3K.
