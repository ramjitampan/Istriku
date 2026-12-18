# Core personal agent

## Alur satu turn

1. main.cpp membaca satu baris dari stdio atau socket abstrak Linux
   `@yukihana-<UID>` (byte awal NUL). SO_PEERCRED memeriksa UID. Server
   melayani satu koneksi pada satu waktu dan tidur saat tidak ada input.
2. behavior.cpp menggabungkan identitas `system`, profil `profile`, preferensi
   `preferences`, mood dan aturan alat. memory.cpp memilih fakta dan riwayat.
3. registry.cpp memilih skema yang relevan berdasarkan petunjuk dalam teks.
   Untuk “lanjutkan” dan beberapa rujukan serupa, alat informasi dari turn
   sebelumnya juga dapat ditawarkan. Qwen memutuskan penggunaan alat dari
   skema tersebut, percakapan dan permintaan. Menyebut nama alat secara
   eksplisit membantu bila frasa tidak dikenali.
4. ollama.cpp mengirim POST streaming ke /api/chat di 127.0.0.1 port 11434
   tanpa proxy. Panggilan native dikumpulkan sampai done dari Ollama.
   Fragmen berindeks bisa berupa objek dengan kunci berbeda atau potongan
   string JSON. Nama yang berubah, indeks berlubang, argumen ganda, atau
   stream putus ditolak. Teks biasa tidak pernah ditafsirkan sebagai shell.
5. agent.cpp memvalidasi seluruh batch terhadap skema yang ditawarkan,
   memeriksa izin per tindakan dan menjalankan alat secara berurutan.
   Hasil terstruktur dikirim sebagai pesan tool. Setelah membaca data luar,
   memori atau file, menjalankan program atau menulis data, permintaan
   berikutnya hanya boleh memberi jawaban. Kalkulasi, jam dan info sistem
   bisa berulang sampai batas panggilan. Batch tidak atomik. Pembatalan
   tidak membatalkan efek tindakan yang sudah berhasil.
6. Hanya jawaban final lengkap yang disimpan bersama pesan pengguna.
   Judul dan URL sumber disimpan pada transaksi yang sama. Saat tool gagal
   atau ditolak, core mengirim error dan menghentikan turn tanpa mengarang
   hasil. Event tool.ok adalah bukti eksekusi, bukan prosa model. Filter
   klaim keberhasilan tanpa panggilan bersifat heuristik.

## Karakter dan memori

Ubah system untuk gaya bicara, profile untuk identitas Ramzy dan preferences
untuk cara menjawab. Nilai awal behavior adalah bilangan bulat 0–100 untuk
affection, assertiveness, playfulness, curiosity, irritation, dan energy.
Kata seperti “kangen”, “wkwk”, “curhat” dan “debug” memengaruhi mood.
Aktivitas alat mengubah energi, rasa ingin tahu atau iritasi. State karakter
berada di RAM per sesi per koneksi, maksimum 32 sesi. Mood dapat berupa
neutral, happy, playful, angry, sad, affectionate, serious, atau sleepy.
Perubahan mood tidak mengubah izin atau membuat aktivitas fiktif.

SQLite menambah tabel dengan CREATE TABLE IF NOT EXISTS. Fakta lama di
memories tetap terbaca. Gunakan pref_ untuk preferensi dan user_ untuk
atribut pengguna. Pencarian mencocokkan kunci, akhiran berawalan tersebut
atau nilai dengan teks lewat SQLite. Maksimal lima fakta relevan, 800 byte
dan enam pasangan percakapan terbaru masuk prompt. Ini pencocokan literal,
tanpa embedding. Fakta bersifat global, riwayat yuki_turns dipisah per sesi.
yuki_revisions menyimpan nilai sebelum penggantian. memory_delete menghapus
fakta serta revisinya setelah izin, tanpa menghapus riwayat obrolan atau
backup. yuki_sources menyimpan judul dan URL per turn. Tidak ada migrasi
otomatis dari database lain. Simpan salinan database sebelum upgrade.

## Registry dan izin

Setiap baris berikut menunjukkan nama dan argumen wajib. Semua argumen
berupa string kecuali args yang berupa array string. Kunci ekstra ditolak.

| Alat | Izin bawaan |
|---|---|
| calculator(expression), datetime(), system_info() | Lokal otomatis |
| web_search(query), web_fetch(url) | Konfirmasi setiap pengiriman |
| memory_search(query), memory_read(key) | Lokal otomatis |
| memory_write(key,value), memory_update(key,value), memory_delete(key) | Konfirmasi setiap perubahan |
| list_directory(path), read_file(path) | auto_read |
| create_file(path,content), create_directory(path) | auto_create tanpa overwrite |
| edit_file(path,content), delete_file(path) | Konfirmasi |
| rename_file(path,destination), move_file(path,destination) | Konfirmasi, tujuan harus baru |
| application_launch(app), terminal_open() | Konfirmasi kecuali alias di auto_launch |
| command_execute(executable,args) | Konfirmasi kecuali pasangan persis di auto_commands |

Ubah permissions di config/local.json. Contoh izin untuk uname dan terminal
yang sudah dipilih sendiri oleh pengguna.

```json
{
  "workspace": "workspace",
  "auto_read": true,
  "auto_create": true,
  "applications": {"terminal":"/usr/bin/x-terminal-emulator"},
  "auto_launch": ["terminal"],
  "auto_commands": [{"executable":"uname","args":["-r"]}]
}
```

Gunakan direktori privat khusus file kerja. Workspace default dibuat saat
pembuatan pertama. Root kustom harus sudah ada. Gunakan . untuk daftar root.
Path absolut, komponen tersembunyi, symlink, file hardlink, nama sensitif dan
sejumlah pola kredensial ditolak. Setiap komponen dibuka dengan openat dan
O_NOFOLLOW. File baru memakai O_EXCL. edit_file mengganti seluruh isi secara
atomik dan menghasilkan file privat 0600. Tidak ada hapus direktori rekursif.
Pemeriksaan nama dan isi bukan pemindai rahasia lengkap. Jangan arahkan root
ke home, repo, profil browser, direktori sistem atau lokasi yang bisa diubah
oleh pihak lain.

Perintah terbatas pada /usr/bin/{uname,date,uptime,df,whoami,nproc,free}
dengan flag diagnostik dalam linux.cpp. Nama lain ditolak meskipun dikonfirmasi.
Tidak ada shell, sudo, operasi Git atau perubahan layanan. Aplikasi harus
terdaftar dan dibuka tanpa argumen. Selain program di /usr/bin, alias zed
mendukung satu lokasi tetap ~/.local/zed.app/bin/zed. File harus executable,
milik UID aktif, bukan symlink dan tidak boleh writable oleh grup atau publik.
Jika memakai config lokal lama, tambahkan pasangan "zed": "~/.local/zed.app/bin/zed"
di permissions.applications. auto_launch tetap kosong secara default.
Nama aplikasi yang tidak cocok ditolak sebelum konfirmasi.
Status started berarti exec berhasil, tidak menjamin jendela sudah muncul.
Batas 5 detik berlaku untuk perintah atau proses peluncuran, bukan masa hidup
aplikasi desktop. Audit lokal di <database>.agent.log hanya berisi waktu,
nama alat dan status. File dikosongkan sekitar 64 KiB.

## Internet dan batas kepercayaan

web_search mengirim hanya query yang disetujui, search_depth basic dan
max_results 3 ke [Tavily Search](https://docs.tavily.com/documentation/api-reference/endpoint/search).
TAVILY_API_KEY dibaca dari environment dan dipasang sebagai Bearer header
khusus endpoint tersebut. Jangan menyetujui kueri berisi data pribadi.
web_fetch hanya menerima HTTPS dengan nama host publik, port default dan
IPv4. libcurl memeriksa alamat socket setelah DNS, menolak jaringan lokal,
proxy, redirect, unduhan di atas 256 KiB dan tipe selain HTML atau teks.
Timeout koneksi 4 detik dan total 12 detik. Penyaringan HTML sederhana
melewatkan script, navigasi, iklan umum, dan sejumlah tag lain. Tidak ada
render JavaScript. Hasil yang masuk ke model dibatasi dan dianggap data
tidak tepercaya. Periksa sendiri URL dan relevansi sumber.

## Event NDJSON dan batas sumber daya

| Event | Makna |
|---|---|
| emotion | emotion dan state karakter |
| activity | idle, thinking, searching, executing, awaiting_confirmation, speaking atau error |
| thinking | Penalaran terdeteksi tanpa isinya |
| confirm | Nama alat, arguments dan accept, atau key/value untuk /ingat |
| tool | Nama alat dan ok, atau saved untuk /ingat |
| source | title dan url, di luar teks percakapan |
| delta | Potongan text |
| error | message, turn gagal, buang tampilan parsial |
| done | Sekali setelah jawaban final tersimpan |

Balas confirm dengan /ya untuk satu operasi. Baris lain menolak. Gunakan
/batal atau SIGUSR1 untuk membatalkan turn, SIGINT atau SIGTERM untuk shutdown.
Pembatalan bersifat kooperatif pada callback transfer, penantian proses dan
batas antaroperasi. Jika model ditawari alat, teks sementara ditahan hingga
jenis respons jelas. Jawaban tanpa alat pada tahap tersebut bisa datang
sebagai satu delta. Percakapan biasa tetap streaming. Bila hasil eksekusi
sudah tersedia, jawaban tambahan ditahan sampai selesai agar kegagalan
inference tidak menampilkan teks parsial yang bertentangan dengan hasil nyata.

- Model qwen3:4b, num_ctx 4096, num_predict 2048, seed 42, keep_alive 2m.
  Gunakan 0s untuk melepas model setelah permintaan. Batas generasi dapat
  diperkecil otomatis berdasarkan perkiraan ukuran konteks, bukan tokenizer.
- think false meminta /no_think pada pesan terakhir chat biasa qwen3. Parser
  thinking Ollama tetap aktif karena template lokal selalu membuka blok think.
  Untuk obrolan santai pendek tanpa tool pada qwen3:4b, core memakai
  penalaran asli dengan temperatur 0,45. Jika tersedia minimal 512 token,
  tahap awal dibatasi 256 token. Jika batas tercapai dengan penalaran,
  satu permintaan lanjutan memakai penalaran turn ini dan sisa anggaran.
  Teks lanjutan diperiksa sebelum dikirim sebagai delta. Penalaran tidak
  disimpan di riwayat. Mode think true dan turn dengan alat tetap memakai
  penalaran normal. Lihat [evaluasi percakapan](evaluasi-percakapan.md).
- agent.max_calls default 3 (1–4), timeout_seconds 240 (5–600),
  confirm_seconds 90 (1–300). Timeout per HTTP Ollama 180 detik.
  Jawaban maksimum 32 KiB, stream 4 MiB, panggilan 8 KiB, isi file baru
  4096 byte, bacaan 1024 byte, hasil tiap alat sekitar 1400 byte sebelum
  pembungkusan JSON. Isi file atau sumber panjang dapat terpotong.

## Pengujian dan pengukuran

CTest unit memeriksa persona, batas behavior, tool, izin, operasi file pada
direktori sementara, database setelah restart, system_info, uname, dan mock
transport Tavily serta halaman HTML. Tidak ada panggilan Tavily asli pada
tes ini. Suite agent memalsukan Ollama lewat HTTP loopback, mengirim fragmen
tool_calls, menguji penolakan dan persetujuan hapus file sementara, memori,
markup, kegagalan stream, batas loop dan /batal. Smoke memeriksa stdio, mode
offline, IPC dan penghentian SIGTERM. Pesan “Permintaan gagal” di stderr
diharapkan untuk kasus negatif.

Perbandingan RSS memakai CTest smoke yang sama. Setelah proses server baru
membuka database uji dan melayani /sesi satu melalui socket Unix, skrip
membaca VmRSS di /proc/<pid>/status sebelum SIGTERM. Pengukuran awal
11.340 KiB (11,07 MiB), pengukuran setelah clean build 11.744 KiB
(11,47 MiB). Selisih sekitar 0,39 MiB. Angka ini bukan peak RSS, tidak
mengukur beban model, Ollama, aplikasi yang dibuka atau VRAM. Hasil antar
proses dapat berubah.

Verifikasi live lokal memakai Ollama sementara dan qwen3:4b yang sudah
terpasang. Chat biasa menghasilkan “Selamat pagi, Ramzy! Apa kabar?”.
Pada tes native, core menerima permintaan calculator, memberikan hasilnya
ke Qwen, lalu menerima 3973 untuk 137 × 29. Dua percobaan sebelumnya
mencapai batas token saat mode reasoning ditukar. Hasil akhir ini tidak
menjamin semua prompt akan selesai. Peluncuran Zed diverifikasi dengan jendela
baru di Hyprland. Web fetch publik dan Tavily live belum diuji.

## Regresi inference setelah tool

Jalankan `bash scripts/live.sh regression` dari root untuk menguji dua
pertanyaan RAM, kalkulator, file di direktori sementara, chat dua giliran
dan recall fakta setelah restart. Skrip menjalankan Ollama lokal sementara
dengan Flash Attention dan cache KV q8_0. Tidak ada perubahan pada layanan
Ollama utama. Untuk diagnostik mandiri, jalankan
`YUKI_INFERENCE_STATS=1 build-v2/yukihana config/config.json --stdio`.
Statistik per permintaan ditulis ke stderr tanpa isi prompt atau penalaran.
eval_count mencakup generasi keseluruhan, sedangkan reasoning_bytes dan
answer_bytes mengukur byte teks masing-masing, bukan jumlah token.

Pada pengujian awal “Berapa RAM yang tersedia sekarang?”, putaran pertama
menggunakan 398 token prompt dan 334 token generasi. Putaran kedua memakai
494 token prompt dan 2048 token generasi, done_reason length, 6399 byte
reasoning dan nol byte jawaban. Hasil tool hanya 147 byte. Urutan pesan
system, user, assistant dengan tool_calls, lalu tool dengan tool_name benar.
Schema dan think masih aktif. Pada pengujian akhir hanya ada satu putaran
dengan 398 token prompt dan 235 token generasi. Jumlah token bisa bervariasi.

Setelah satu eksekusi berhasil, core dapat langsung menyampaikan RAM
tersedia dari MemAvailable Linux dan RAM total, hasil ekspresi yang cocok
dengan input, atau konfirmasi tindakan berdasarkan hasil aktual, termasuk
file yang isinya disusun model. Jika inference penjelasan gagal, hasil yang
sudah ada disampaikan tanpa menjalankan ulang tindakan. Jalur ini menyimpan
jawaban dan mengirim satu done.
Instruksi tambahan, permintaan gabungan dan rangkaian alat tetap melalui
agent loop. Tidak ada retry otomatis saat length. Riwayat untuk inference
dipilih dari pertanyaan terdahulu yang memiliki istilah relevan atau rujukan
lanjutan, tanpa menghapus isi /riwayat. Penyaringan ini bersifat leksikal.
