# Yukihana · core lokal

Engine C++20 untuk Debian Linux. Ollama menangani inferensi, libcurl membaca
NDJSON dari /api/chat dan SQLite menyimpan percakapan. Tidak ada frontend,
layanan cloud, atau runtime Python.

## Build dari root repo

Gunakan GCC 12+, CMake 3.18+, libcurl dan Ollama lokal. Paket Debian untuk
build dan tes dapat dipasang dengan perintah berikut.

```sh
sudo apt install build-essential cmake libcurl4-openssl-dev libsqlite3-dev perl curl
cmake -S core -B build-v2
cmake --build build-v2 -j2
ctest --test-dir build-v2 -V
```

CMake menggunakan SQLite sistem jika tersedia, dengan fallback amalgamasi
yang sudah ada di third_party. Header nlohmann/json juga tersedia di repo.
Perl hanya dipakai tes. Jangan membersihkan direktori build lama sembarangan
karena build/memory.db dan build/bin/memory.db merupakan data lama.

## Jalankan

Periksa `curl -fsS http://127.0.0.1:11434/api/tags`. Jika belum ada server,
jalankan di terminal terpisah dengan model lokal yang sudah tersedia.

```sh
OLLAMA_NO_CLOUD=1 OLLAMA_MODELS=/mnt/Hamonangan/modelsAI/Ollama ollama serve
```

Dari root repo pilih satu mode.

```sh
build-v2/yukihana config/config.json --stdio
# atau server Unix
build-v2/yukihana
```

Ketik satu pesan UTF-8 per baris. Keluaran berupa satu objek JSON per baris.
Event thinking hanya menandakan aktivitas, delta berisi text, done berarti
pasangan pesan telah disimpan. Buang hasil parsial saat menerima error.
Server memakai socket abstrak Linux `@yukihana-<UID>` (byte NUL di depan
nama). SO_PEERCRED membatasi akses ke UID yang sama. Satu klien dilayani
pada satu waktu. SIGINT dan SIGTERM menghentikan core.

| Perintah | Fungsi |
|---|---|
| /sesi | Daftar hingga 100 sesi tersimpan |
| /sesi kerja | Pilih sesi, tersimpan setelah respons sukses |
| /riwayat | Tampilkan 12 pasangan terakhir |
| /ingat user_name Hana | Ajukan penyimpanan atau penggantian fakta |
| /ya | Setujui permintaan terakhir, baris lain membatalkannya |
| /memori | Lihat hingga 32 fakta global |
| /keluar | Tutup koneksi atau akhiri mode stdio |

Sesi awal bernama utama. Nama sesi dan kunci menerima 1–48 karakter ASCII
alfanumerik, garis bawah atau tanda hubung. Fakta maksimal 256 byte.
Fakta ditambahkan secara eksplisit. Model tidak bisa mengeksekusi perintah.
Riwayat disimpan otomatis, termasuk isi pesan pribadi, dalam SQLite tanpa
enkripsi. Lindungi database dan backup dengan izin filesystem lokal.

## Konfigurasi dan batas

Salin config/config.json ke config/local.json untuk penyesuaian dan berikan
path tersebut sebagai argumen pertama. Path database relatif terhadap direktori
kerja. Default memory.db memakai tabel memories lama dan menambah yuki_turns
serta indeks saat pertama dijalankan. Dua database lain tidak digabung otomatis.

- model default qwen3:4b, port 11434 hanya pada IPv4 loopback, tanpa proxy.
- system mengatur kepribadian, bahasa, dan cara merespons curhat.
- num_ctx default 4096 (2048–16384). Prompt menyertakan maksimal enam
  pasangan utuh terbaru dan hingga 800 byte fakta. Estimasi konservatif
  berdasarkan byte, bukan tokenizer. Seed 42 untuk keterulangan. Output dibatasi setengah konteks termasuk
  reasoning. Respons terpotong atau gagal tidak masuk riwayat.
- Biarkan think true untuk template qwen3 lokal agar Ollama memisahkan
  penalaran. Isi field thinking dan reasoning tidak disimpan. Mode false
  pada template ini bisa mengirim penalaran sebagai content.
- keep_alive default 2m. Gunakan 0s untuk melepas model setelah permintaan.
  Timeout HTTP 180 detik.

## Verifikasi

CTest menjalankan mock HTTP lokal, simulasi offline, stream terpotong,
persetujuan memori, pemulihan sesi, IPC, pengukuran RSS dan SIGTERM.
Hentikan server Yukihana dengan UID yang sama sebelum tes.
`bash scripts/live.sh` menjalankan Ollama sementara di 127.0.0.1 port 11578
dengan database uji dan memeriksa kalimat Indonesia yang dirakit dari delta.
Tes ini memerlukan model yang sudah ada. Tidak ada unduhan model.

Lihat [audit](docs/audit.md) dan [inventaris penghapusan](docs/removed.txt).
