# Menyiapkan backend komunitas

Setelah pemilik mod menyiapkan backend satu kali, pemain menggunakan UI **Gallery** dan **AI** langsung di dalam game. Pemain tidak perlu memasukkan provider API key. Jangan pernah memasukkan `service_role` atau provider key ke mod atau Git.

## Setup pemilik (satu kali)

1. Buat project Supabase di akun pemilik.
2. Salin **Project Ref** dari URL project.
3. Install Supabase CLI dan jalankan `supabase login` sekali. Jalankan script setup dari folder repository:

   ```powershell
   Set-Location D:\image-overlay
   .\scripts\setup_supabase.ps1 `
     -KeysJson "$env:USERPROFILE\Downloads\freellmapi-keys.json" `
     -ProjectRef "YOUR_PROJECT_REF" `
     -ConfirmHostedChanges
   ```

`-ConfirmHostedChanges` secara eksplisit mengizinkan operasi hosted non-interaktif; tanpa flag ini, Supabase CLI dapat meminta konfirmasi. Script link ke project, menjalankan migration remote, memasukkan provider API keys yang ditemukan di file export sebagai Supabase secrets, lalu deploy fungsi AI dan galeri. Saat setup, file `.env` rahasia dibuat sementara di folder temp Windows dan dihapus setelah CLI selesai; key tidak disimpan dalam repo atau `.geode`. Kalau OpenRouter key tersedia dalam file export, script juga menyimpannya sebagai secret dan OpenRouter `openrouter/free` menjadi provider prioritas. FreeLLMAPI butuh endpoint aktif dan compatible API; domain saat ini tidak menyediakan endpoint API yang dapat diverifikasi.

Migration membuat bucket privat untuk JPEG, PNG, WebP, dan GIF hingga 10 MiB. Gambar terbit SFW dapat dibrowse tanpa login; upload memerlukan akun. Di Gallery, **Browse** menampilkan thumbnail, tag, dan rating SFW/NSFW; gambar dapat difilter lalu dipilih untuk dimuat ke overlay. **Upload** meminta judul, rating, dan tag (preset atau tag khusus yang dipisahkan koma); setelah berhasil, gambar dipublikasikan dan daftar Browse diperbarui. Gambar NSFW hanya tersedia untuk pengguna login. AI chat dibatasi 8 permintaan/menit dan 60/hari per alamat jaringan.

## Autentikasi

- Aktifkan Email provider dan tentukan kebijakan konfirmasi email di **Authentication → Providers**. Pemain bisa mendaftar dan masuk di dalam tab Gallery.
- Jika login melaporkan email belum dikonfirmasi, konfirmasi lewat tautan email atau nonaktifkan konfirmasi email pada provider Email. Untuk akun yang sudah terdaftar, gunakan **Sign in**, bukan **Sign up**; pesan kegagalan dari Supabase sekarang ditampilkan agar masalah seperti ini tidak tertutup pesan umum.
- Untuk Discord, aktifkan provider Discord dan daftarkan OAuth client di Discord Developer Portal. Atur callback Supabase yang ditampilkan pada halaman provider. Aplikasi native harus menyelesaikan OAuth redirect/PKCE sebelum tombol Discord di mod dapat dipakai.
- Atur URL redirect yang diizinkan sesuai callback yang nanti dipakai client.

## Provider AI

Jika file export tidak memuat key OpenRouter, pemilik boleh menyimpan secret OpenRouter melalui Supabase CLI:

```powershell
supabase secrets set OPENROUTER_API_KEY=YOUR_OPENROUTER_KEY
supabase functions deploy ai-chat
supabase functions deploy ai-tags
supabase functions deploy community-image
```

Chat mencoba OpenRouter free terlebih dahulu, lalu FreeLLMAPI bila endpoint/key dikonfigurasi, kemudian provider lain yang ada dalam file export. Tidak ada fallback OpenRouter berbayar. Kuota/model bergantung provider. Fitur saran tag gambar memerlukan OpenRouter vision key terpisah.

`community-image` menjadi proxy byte gambar: SFW hanya jika sudah terbit; akses NSFW memerlukan sesi login yang valid di setiap permintaan. Respons tidak di-cache dan tidak membagikan signed URL.

## Menghubungkan game

Setelah setup backend, buka **Gallery** di mod. Project URL sudah terisi sebagai default; masukkan `anon`/publishable key dari **Project Settings → API**, lalu tekan **Connect**. URL dan key tersebut adalah konfigurasi client publik dan disimpan lokal pada data mod; jangan masukkan service-role/provider secret. Endpoint chat dibentuk otomatis sebagai `/functions/v1/ai-chat` dari Project URL. Email/password, Browse, dan upload dikerjakan dari menu yang sama.

Project Supabase harus dibuat oleh pemilik. Jalankan setup dengan Project Ref dari project yang memang ingin dipakai.

## Email confirmation dan website

Email signup diarahkan ke `https://mimiixann-bit.github.io/image-overlay/confirmed.html`. Halaman GitHub Pages berada di folder `docs/`; aktifkan melalui repository **Settings → Pages → Build and deployment → Deploy from a branch**, pilih `main` dan folder `/docs`. URL redirect harus tetap terdaftar pada Auth URL Configuration di Supabase.

Template bawaan dapat tetap menampilkan pengirim `Supabase Auth`. Mengubah nama/alamat pengirim menjadi Image Overlay memerlukan SMTP khusus dengan domain pengirim yang diverifikasi. Pada project Supabase Free yang dibuat setelah 3 Juni 2026, template email juga tidak dapat dikustomisasi selama masih memakai layanan email bawaan. Jangan gunakan alamat pengirim yang bukan milik Anda.
