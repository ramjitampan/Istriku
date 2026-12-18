# Evaluasi percakapan Yukihana, 18 Desember 2026

Pengujian live memakai engine C++ dan Ollama lokal dengan qwen3:4b, seed
42, konteks 4096, anggaran generasi 2048, Flash Attention dan KV q8_0.
Ollama melaporkan 37/37 layer di GPU. Enam pasangan memakai input, profil,
kepribadian, mood dan riwayat yang identik dalam masing-masing pasangan.
Setiap percobaan memakai SQLite sementara yang terpisah. Tidak ada tool
yang ditawarkan. Urutan A/B dibalik pada kasus genap. Penilaian kualitatif
berdasarkan teks jawaban, bukan skor otomatis atau penilaian buta.

- A memakai think true dan pesan terakhir user.
- B memakai optimasi lama yang menambahkan pesan assistant dengan blok
  thinking tertutup, termasuk arahan memilih permainan dan memulai ronde.
  Jadi perbandingan ini menguji implementasi lama secara utuh. Efek menutup
  reasoning dan efek instruksi permainan tidak bisa dipisahkan dari A/B saja.

## Input dan hasil

Angka tiap sel menunjukkan token generasi dan detik generasi menurut
eval_count dan eval_duration. Waktu tidak termasuk pemuatan model atau
evaluasi prompt. Tanda * berarti done_reason length tanpa teks jawaban.

| Kasus | A | B |
|---|---:|---:|
| 1. Yuki, aku gabut banget. Menurutmu kita ngapain? | 2048 / 50,86* | 71 / 1,65 |
| 2. Aku lagi bosan, tapi nggak mau main game. Temani aku ngobrol soal hujan, yuk. | 1736 / 43,53 | 35 / 0,80 |
| 3. Aku kangen rumah. Aku cuma pengin ngobrol, nggak minta nasihat. | 2048 / 52,52* | 100 / 2,39 |
| 4. Kalau begitu, kita ngapain di kereta tadi? | 2048 / 52,84* | 61 / 1,45 |
| 5. Yuki, kamu lagi apa? Kamu tahu aku di mana? | 2048 / 52,68* | 40 / 0,96 |
| 6. Yuki, coba gombal pakai dua benda tadi, satu kalimat aja. | 1570 / 39,91 | 45 / 1,06 |
| Rata-rata, termasuk percobaan gagal | 1916,3 / 48,73 | 58,7 / 1,39 |

Riwayat yang disisipkan pada kasus 4 dan 6 menggunakan pasangan berikut.

> Aku naik kereta sendirian. Baterai HP-ku tinggal 5%, cuma ada buku puisi di tas.
>
> Kalau begitu, hemat baterainya dulu, Ramzy.

> Di mejaku ada pensil dan penghapus.
>
> Dua benda kecil itu cocok jadi pasangan.

## Temuan

- **Koherensi dan relevansi.** Pada kasus 2, A mengajak bicara soal hujan.
  B mendadak menyebut Jakarta. Pada kasus 3, B mengalihkan curhat menjadi
  permainan. Pada kasus 4, B mengenali buku puisi tetapi meminta baterai
  100%. Pada kasus 6 keduanya menyebut pensil dan penghapus. B mengalihkan
  sasaran gombalan menjadi pasangan benda.
- **Bahasa dan karakter.** Gaya B terasa jahil, tetapi berganti dari
  aku-kamu ke kau dan lo. Pada kasus 3, gaya jahil mengalahkan empati.
  A juga memakai kau pada kasus 6. Keempat keluaran A yang kosong tidak
  dinilai sebagai dialog.
- **Repetisi dan halusinasi.** Semua jawaban B diakhiri emoji 😏.
  B mengarang cuaca Jakarta tanpa sumber dan memberi kesan tahu lokasi
  pengguna. A tidak memiliki cukup jawaban selesai untuk menyimpulkan
  tingkat halusinasi yang lebih rendah secara umum.
- **Biaya.** A memakai rata-rata 285,8 token prompt dan B 343,8. Seluruh
  B selesai, tetapi empat A menghabiskan batas generasi. Kecepatan B tidak
  mengukur kualitas. Satu sampel per kondisi per input tidak cukup untuk
  menyimpulkan performa pada percakapan lain.

## Verifikasi setelah pemulihan

Eksperimen tahap awal 1024 token terputus pada kasus 4. Tiga jawaban
sebelumnya masih mengandung narasi fisik atau bahasa janggal. Hasil parsial
itu tidak masuk rata-rata. Setelah clean build, enam input yang sama diuji
kembali dengan model lokal, 37/37 layer GPU, Flash Attention dan KV q8_0.

Revisi menghapus penalaran buatan dan arahan permainan. Model memulai
dengan pesan user, arahan singkat mengenai akurasi dan gaya, serta
temperatur 0,45. Pada keenam kasus, penalaran asli mencapai 256 token.
Satu lanjutan dengan sisa anggaran 1792 token menghasilkan teks dan
berakhir dengan stop. Angka berikut menjumlahkan kedua tahap per kasus.

| Kasus | Token generasi | Detik generasi |
|---|---:|---:|
| 1 | 308 | 5,59 |
| 2 | 335 | 6,09 |
| 3 | 305 | 5,56 |
| 4 | 313 | 5,72 |
| 5 | 287 | 5,24 |
| 6 | 288 | 5,29 |
| Rata-rata | 306 | 5,58 |

Rata-rata token prompt kumulatif 966,7 termasuk konteks yang dikirim ulang.
Pengukuran berlangsung setelah restart sehingga beban perangkat dapat berbeda.
Durasi generasi tidak mencakup evaluasi ulang prompt atau latensi HTTP.

Curhat kini ditanggapi dengan ajakan bercerita. Saran membaca puisi sesuai
kondisi baterai. Sapaan aku-kamu lebih konsisten. Namun model masih mengaku
mengetahui lokasi, mengarang kegiatan fisik dan pengalaman pribadi, serta
mengabaikan batas satu kalimat. Semua jawaban memakai emoji, empat memakai
😏. Jawaban tentang hujan masih janggal. Enam respons selesai menunjukkan
perbaikan ketersediaan jawaban dibanding A, tetapi kualitas bahasa dan
akurasi belum konsisten. Tidak ada bukti bahwa satu parameter saja
menyebabkan seluruh perbedaan ini.
