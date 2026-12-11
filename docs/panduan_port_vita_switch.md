```
LANGKAH PORT GAME PS VITA KE NINTENDO SWITCH (HOMEBREW)
Metode: rekompilasi statis ARMv7 -> C, HLE fungsi sistem Vita, renderer Vulkan (NVK/Mesa).
Contoh nyata: Toukiden 2 (PCSE00940), berbasis SenranEV-Vita.

ATURAN
- Hanya untuk game milik sendiri. Modul harus sudah terdekripsi.
- Jangan commit/unggah dump game, executable, aset, firmware, atau kunci.
- Repo yang berisi hasil rekompilasi atau aset harus PRIVAT. Cek sebelum push dan sebelum build.
- Bedakan status: "ter-push", "ter-build", "teruji di konsol".
- Jangan ubah resolusi atau clock GPU tanpa izin pemilik proyek.

A. PERSIAPAN
1. Ambil port acuan yang sudah jalan (lapisan platform Switch, renderer, audio, video). Jangan mulai dari nol.
2. Kumpulkan modul game: eboot.elf, modul pendukung (libc, libfiber, libult, libsystemgesture), dan folder data game. Taruh ELF di dump/.
3. Siapkan ELF: TOOLS/vita_elf_prep.py dengan database NID dari vita-headers (kunci versinya).

B. REKOMPILASI
4. Jalankan TOOLS/ci/recompile.sh <dump> <kerja> <vita-headers>. Isinya: llvm-objdump, armrecomp.py, recomp_link.py.
5. Sesuaikan alamat override setjmp/fiber untuk game ini.

C. BOOT DI HOST (PC x86_64)
6. Jalankan di host sampai boot. Catat setiap fungsi yang belum ada di log.
7. Lengkapi HLE berdasarkan log: kernel, IO, display, input, audio, dialog, save data, trofi, DLC.

D. LAPISAN SWITCH
8. Tambahkan: path SD, title ID, input, audio, crash handler (tulis debug.log), config.ini.

E. BUILD
9. Build NRO lewat GitHub Actions: devkitA64 (Docker) + SDK Vulkan dari MesaBO2-Switch.
10. Beri judul dan ikon (JPEG 256x256). Pastikan icon.jpg ikut ter-build.

F. PASANG DI SWITCH
11. Salin NRO, folder game, dan ELF ke /switch/<NamaPort>/.
12. Jalankan lewat title override.

G. SIKLUS PERBAIKAN
13. Ulangi: kirim debug.log/crash report -> cari akar masalah -> perbaiki -> build -> uji.
14. Urutan target: boot -> logo -> video pembuka -> menu judul -> input nama -> gameplay -> battle -> save/load.

H. GAMEPLAY
15. Petakan tombol dan layar sentuh.
16. Periksa keyboard (swkbd), save, dan DLC.
17. Sediakan opsi ZL/ZR jika serangan tahan menyulitkan kamera.

I. PERFORMA (setelah bisa dimainkan)
18. Ukur dulu (perf_report, meter frame/GPU). Jangan menebak.
19. Buang log yang berulang dan dump diagnostik.
20. Bedakan penyebab: CPU renderer, GPU, atau limiter frame. Jangan sentuh limiter vblank (logika game terkunci padanya).
21. Optimasi hanya bagian yang terbukti terbesar; satu perubahan per build.

MASALAH UMUM
- Video crash saat dibuka: FFmpeg membaca "sdmc:" sebagai protokol. Awali path dengan "file:".
- Crash decode audio video: diduga balapan antar-thread. Pakai mutex, lewati paket rusak.
- Keyboard tidak muncul: sceImeDialog hanya tiruan. Panggil swkbd.
- Game sangat berat: log "ONCE" ternyata berulang ke SD. Jadikan benar-benar sekali.
- Ikon rusak/kosong: icon.jpg tidak ikut di-build.
- Build gagal ambil SDK: berkas tertahan .gitignore atau akses repo. Cek berkas ada di remote.
- Freeze di renderer: jangan pakai fence tambahan per frame; satu fence per scene.
```
