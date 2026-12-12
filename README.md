# God of War Collection — port PS Vita (PCSA00126) ke Nintendo Switch

Rekompilasi statis ARMv7 → C, HLE sistem Vita, dan perender Vulkan (NVK) lewat
[MesaBO2-Switch](https://github.com/ifrittrifi/MesaBO2-Switch). Basis kode: Toukiden-Switch.

**Status:** God of War dan God of War II sudah teruji di konsol, umumnya 30 fps.

## Build (GitHub Actions, repository harus privat)
`dump/` berisi modul terdekripsi milik sendiri: `eboot.elf`, `gow1.elf`, `gow2.elf`, `libc.elf`, `libfios2.elf`. Workflow `godofwar-nro` menghasilkan NRO
`GodofWar-Switch`. MesaBO2-Switch harus mengizinkan akses dari repo ini (Settings → Actions → General → Access).

## Kartu SD
```
/switch/GodofWar-Switch/GodofWar-Switch.nro
/switch/GodofWar-Switch/PCSA00126/              isi folder game + eboot.elf, gow1.elf, gow2.elf
/switch/GodofWar-Switch/PCSA00126/sce_module/   libc.elf, libfios2.elf
```
Jalankan lewat *title override* (tahan R saat membuka game). `config.ini` dan `GodofWar-Switch.log` ada di
`/switch/GodofWar-Switch/`.

## Kontrol
B = ✕, A = ○, Y = □, X = △, L/R = L1/R1, ZL/ZR = L2/R2, + = Start, − = Select. Saat film, **+** melewati film.

## Cheat (`config.ini`)
| kunci | nilai |
|---|---|
| `regen_health`, `regen_magic` | persen dari maksimum tiap 1 detik (0.1–100.0), `0.0` = mati |
| `unlock_everything` | `true`: kostum, tingkat kesulitan, bonus; GoW II juga challenge dan Urns of Power |
| `unlimited_red_orb` | `false` = mati, angka = jumlah red orb (maks GoW 60000, GoW II 999999) |
| `unlimited_jump` | `true`: lompat ganda berulang di udara |

## Kekurangan
- Fps bisa turun ke ±23–25 di area dengan efek blur/glow berat.

## Aturan data
Repository ini harus tetap privat (`dump/` berisi executable game). Jangan unggah kunci, firmware, atau aset game.

## Lisensi
GPL-2.0 (`LICENSE`). Basis: Toukiden-Switch; perender dan modul dari Vita3K.
