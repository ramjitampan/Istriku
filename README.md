# Yukihana · personal agent lokal Ramzy

Core C++20 untuk Debian Linux. Yuki memakai Ollama lokal untuk percakapan
dan pemilihan alat, SQLite untuk memori, serta libcurl untuk streaming.
Akses internet hanya melalui alat web dengan persetujuan. Tidak ada frontend.

## Build dan pengujian dari root repo

GCC 12+, CMake 3.18+, libcurl 7.85+ dan Linux dengan renameat2 serta
close_range. Paket Debian yang relevan dapat dipasang dengan perintah berikut.

```sh
sudo apt install build-essential cmake libcurl4-openssl-dev libsqlite3-dev perl curl
cmake -S core -B build-v2
cmake --build build-v2 -j2
ctest --test-dir build-v2 -V
```

CMake memilih SQLite sistem atau amalgamasi yang sudah ada di third_party.
Header nlohmann/json tersedia di repo. Perl hanya dipakai tes. Hentikan server
Yukihana dengan UID yang sama sebelum menjalankan smoke test. Jangan menghapus
build lama yang berisi build/memory.db dan build/bin/memory.db.

## Mulai

Periksa `curl -fsS http://127.0.0.1:11434/api/tags`. Jika belum ada server,
jalankan Ollama di terminal terpisah dengan model yang sudah tersedia.

```sh
OLLAMA_NO_CLOUD=1 OLLAMA_MODELS=/mnt/Hamonangan/modelsAI/Ollama ollama serve
```

Dari root repo pilih satu mode.

```sh
build-v2/yukihana config/config.json --stdio
# atau server Unix
build-v2/yukihana
```

Masukkan satu pesan UTF-8 per baris. Coba “Yuki, hitung 137 * 29 pakai
calculator” atau “Buat file catatan.txt berisi beli kopi”. Baca event confirm
sebelum mengetik /ya. Respons protokol berupa NDJSON. Hanya delta.text yang
merupakan potongan jawaban.

| Perintah | Fungsi |
|---|---|
| /sesi | Daftar hingga 100 sesi tersimpan |
| /sesi kerja | Pilih sesi dan baca riwayat |
| /riwayat | Tampilkan 12 pasangan terbaru |
| /ingat pref_kopi pahit | Usulkan atau perbarui preferensi |
| /ya | Setujui satu tindakan yang menunggu, baris lain menolaknya |
| /memori | Lihat hingga 32 fakta global |
| /sumber | Lihat judul dan URL pada turn terakhir sesi |
| /batal | Batalkan turn yang sedang berlangsung |
| /keluar | Tutup koneksi atau akhiri mode stdio |

Sesi awal bernama utama. Nama sesi dan kunci menerima 1–48 karakter ASCII
alfanumerik, garis bawah atau tanda hubung. Fakta maksimum 256 byte.

## Konfigurasi

Salin config/config.json ke config/local.json untuk pengaturan pribadi. Berikan
path tersebut sebagai argumen pertama saat menjalankan core. Semua path relatif
terhadap direktori kerja. Jangan simpan kredensial dalam prompt, chat, atau file
konfigurasi. Database menyimpan riwayat percakapan tanpa enkripsi.

Untuk pencarian Tavily, atur TAVILY_API_KEY di environment proses core.
Contoh berikut membaca kunci tanpa menampilkannya atau menulisnya ke histori shell.

```bash
read -rs -p 'Tavily key ' TAVILY_API_KEY
export TAVILY_API_KEY
build-v2/yukihana config/config.json --stdio
unset TAVILY_API_KEY
```

Tanpa kunci hanya web_search yang tidak tersedia. Periksa kueri dan URL dalam
event confirm karena isinya akan keluar dari komputer jika disetujui.
Simpan hanya file kerja nonrahasia di workspace/.

Baca [arsitektur, izin dan protokol](docs/agent.md), [audit V2](docs/audit.md)
dan [daftar penghapusan sebelumnya](docs/removed.txt).

## Verifikasi live opsional

```sh
bash scripts/live.sh
bash scripts/live.sh tools
```

Masing-masing tes menjalankan Ollama sementara di 127.0.0.1 port 11578,
memakai database temporer, lalu menghentikan proses tersebut. Tes pertama
memeriksa sapaan Indonesia. Tes kedua memerlukan event sukses calculator,
hasil 3973, dan satu done. Tidak ada unduhan model.
