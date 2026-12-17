# Audit rebuild-v2

Basis Git 417f7878f96592f0b719dee54ee247ae3602ab18. Sebelum pembersihan,
123 file src, tests dan training dibandingkan dengan HEAD menggunakan
git diff --ignore-cr-at-eol. Tidak ada perbedaan substantif. Hal yang sama
berlaku untuk konfigurasi, CMake, dokumentasi dan aturan ignore lama.
Untuk melihat file lama gunakan `git show 417f7878:src/main.cpp`.

| Komponen yang dilepas | Alasan |
|---|---|
| src/ui, tray, system, remote, core lama | Win32, kontrol desktop dan HTTP remote digantikan core lokal dan IPC Unix |
| src/audio, voice, Whisper, model suara, resampler, TTS | Versi teks tidak memerlukan audio |
| src/ai, utils, chat, memory, config lama | Klien cloud dan utilitas Windows dilepas, transport libcurl, persona, sesi dan penyimpanan ditulis ulang |
| training | Eksperimen QLoRA, Python dan publikasi Hub di luar runtime lokal |
| tests dan CMake lama | Target Windows dan API lama digantikan CTest integrasi Linux |
| third_party/nlohmann/sqlite | Dua file kosong duplikat |
| build Windows | Executable dan cache khusus platform lama |
| PROJECT_CLEANUP_AUDIT.md | Laporan lama tersedia di histori |

Whisper merupakan gitlink 7695a5331230c585f5ce92291c4256973985ae5a.
Checkout sesuai commit tersebut setelah normalisasi akhir baris. File tambahan
berupa build dan dua bobot suara. Histori Git dependensi tetap ada secara
lokal di .whisper-history.git, tanpa working tree. Tidak ada integrasi langsung
llama.cpp untuk LLM pada target baru. Konfigurasi lama memilih gemma3:4b.

Tiga database berbeda telah disalin ke .backup/v1 dengan struktur relatif
dan diverifikasi byte demi byte. Uji tulis dan baca memakai salinan sementara.
Data asli, histori proyek dan remote dipertahankan. Tidak ada migrasi paksa.
