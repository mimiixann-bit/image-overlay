# Menyiapkan backend komunitas

Setelah pemilik mod menyiapkan backend satu kali, pemain menggunakan UI **Gallery** dan **AI** langsung di dalam game. Pemain tidak perlu memasukkan provider API key. Jangan pernah memasukkan `service_role` atau provider key ke mod atau Git.

## Setup pemilik (satu kali)

1. Buat project Supabase di akun pemilik dan simpan password database.
2. Salin **Project Ref** dari URL project.
3. Install Supabase CLI. Jalankan script setup dari folder repository:

   ```powershell
   Set-Location D:\image-overlay
   .\scripts\setup_supabase.ps1 `
     -KeysJson "$env:USERPROFILE\Downloads\freellmapi-keys.json" `
     -ProjectRef "YOUR_PROJECT_REF"
   ```

Script meminta Supabase CLI login, link ke project, menjalankan migration, memasukkan provider API keys yang ditemukan di file export sebagai Supabase secrets, lalu deploy fungsi AI dan galeri. Saat setup, file `.env` rahasia dibuat sementara di folder temp Windows dan dihapus setelah CLI selesai; key tidak disimpan dalam repo atau `.geode`. Kalau OpenRouter key tersedia dalam file export, script juga menyimpannya sebagai secret dan OpenRouter `openrouter/free` menjadi provider prioritas. FreeLLMAPI butuh endpoint aktif dan compatible API; domain saat ini tidak menyediakan endpoint API yang dapat diverifikasi.

Migration membuat bucket privat untuk JPEG, PNG, dan WebP hingga 10 MiB. Gambar terbit SFW dapat dibrowse tanpa login; upload memerlukan akun. Gambar NSFW hanya tersedia untuk pengguna login. AI chat dibatasi 8 permintaan/menit dan 60/hari per alamat jaringan.

## Autentikasi

- Aktifkan Email provider dan tentukan kebijakan konfirmasi email di **Authentication → Providers**. Pemain bisa mendaftar dan masuk di dalam tab Gallery.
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

Setelah setup backend, buka **Gallery** di mod, isi Project URL dan `anon`/publishable key dari **Project Settings → API**, lalu tekan **Connect**. URL dan key tersebut adalah konfigurasi client publik dan disimpan lokal pada data mod; jangan masukkan service-role/provider secret. Email/password, Browse, dan upload dikerjakan dari menu yang sama.

Project Supabase tidak dapat dibuat otomatis tanpa login dan persetujuan pemilik. Proyek ini belum terhubung ke project live karena Project Ref dan akses akun belum tersedia.
