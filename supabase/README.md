# Menyiapkan backend komunitas

Fitur Browse, upload, login, dan AI online memerlukan satu project Supabase milik pemilik mod. Project belum bisa dipakai live sampai URL, public/publishable key, dan secret OpenRouter diatur. Jangan pernah memasukkan `service_role` atau OpenRouter key ke mod, Git, atau chat.

## 1. Buat project Supabase

1. Buat project baru di Supabase dan simpan password database dengan aman.
2. Salin project URL dan key `anon`/publishable dari **Project Settings → API**. Key ini memang digunakan client; keamanan data tetap dijaga oleh RLS.
3. Install Supabase CLI, lalu dari folder repository jalankan:

   ```powershell
   supabase login
   supabase link --project-ref YOUR_PROJECT_REF
   supabase db push
   ```

Migration membuat tabel metadata galeri dan bucket privat berukuran maksimal 10 MiB untuk JPEG, PNG, dan WebP. SFW yang terbit dapat dibrowse tanpa login; gambar NSFW hanya dapat dibrowse setelah login. File asli tetap privat.

## 2. Atur autentikasi

- Aktifkan Email provider di **Authentication → Providers**.
- Untuk Discord, aktifkan provider Discord dan daftarkan OAuth client di Discord Developer Portal. Atur callback Supabase yang ditampilkan pada halaman provider. Aplikasi native harus menyelesaikan OAuth redirect/PKCE sebelum tombol Discord di mod dapat dipakai.
- Atur URL redirect yang diizinkan sesuai callback yang nanti dipakai client.

## 3. Aktifkan proxy AI gratis

Buat API key OpenRouter dan simpan hanya sebagai secret di Edge Functions:

```powershell
supabase secrets set OPENROUTER_API_KEY=YOUR_OPENROUTER_KEY
supabase functions deploy ai-chat
supabase functions deploy ai-tags
supabase functions deploy community-image
```

Kedua fungsi hanya menggunakan model router gratis `openrouter/free`. Ketersediaan model gratis, kuota, dan dukungan gambar bergantung pada provider; layanan dapat menolak permintaan saat model gratis sedang tidak tersedia dan tidak melakukan fallback berbayar. Fungsi analisis gambar hanya menerima objek milik user yang sedang login. Foto dikirim ke OpenRouter hanya ketika publisher secara eksplisit meminta saran tag; saran tag dan NSFW harus dikonfirmasi publisher.

`community-image` menjadi proxy byte gambar: SFW hanya jika sudah terbit; akses NSFW memerlukan sesi login yang valid di setiap permintaan. Respons tidak di-cache dan tidak membagikan signed URL.

## Status

Migration dan fungsi server sudah disiapkan, tetapi belum dapat di-deploy atau diuji terhadap project nyata sampai project Supabase tersedia. Key project dan redirect OAuth juga perlu dihubungkan pada build/client Geode sebelum fitur online dapat digunakan.

## Setup otomatis tanpa menaruh key di game atau repository

Gunakan skrip [setup_supabase.ps1](../scripts/setup_supabase.ps1). Skrip membaca file export key lokal, memasukkan provider key sebagai Supabase secrets, menjalankan migration, dan men-deploy Edge Functions. Tidak ada key yang ditulis ke source atau paket `.geode`.

Contoh:

```powershell
Set-Location D:\image-overlay
.\scripts\setup_supabase.ps1 `
  -KeysJson "$env:USERPROFILE\Downloads\freellmapi-keys.json" `
  -ProjectRef "YOUR_PROJECT_REF" `
  -OpenRouterKey "OPTIONAL_OPENROUTER_KEY"
```

Skrip mendukung secret Google, Groq, dan Mistral dari file export serta OpenRouter melalui parameter `-OpenRouterKey`. Untuk FreeLLMAPI yang memiliki endpoint kompatibel, tambahkan:

```powershell
.\scripts\setup_supabase.ps1 `
  -KeysJson "$env:USERPROFILE\Downloads\freellmapi-keys.json" `
  -ProjectRef "YOUR_PROJECT_REF" `
  -FreeLlmApiUrl "https://YOUR_FREE_LLM_ENDPOINT" `
  -FreeLlmApiKey "YOUR_FREE_LLM_KEY" `
  -FreeLlmModel "YOUR_MODEL"
```

Urutan provider AI Edge Function: OpenRouter `openrouter/free`, lalu endpoint FreeLLMAPI yang dikonfigurasi, lalu Groq, Mistral, dan Google Gemini. Tidak ada fallback berbayar OpenRouter.
