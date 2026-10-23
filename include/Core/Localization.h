#pragma once

#include "Core/Settings.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

// Centralized bilingual text for UI labels and user-facing task messages.
// English (United States) is the canonical/default language.
namespace Localization {
    struct Pair { const char* en; const char* id; };

    inline const std::vector<Pair>& Phrases() {
        static const std::vector<Pair> phrases = {
            {"Enter one item per line: a video/playlist URL supported by yt-dlp, or a song title in Artist - Title format. Empty lines are skipped.", "Masukkan satu item per baris: URL video/daftar putar yang didukung yt-dlp atau judul lagu dalam format Artis - Judul. Baris kosong akan dilewati."},
            {"Poppler is unpacked into tools/poppler. The official 64-bit Ghostscript installer is downloaded and launched separately.", "Poppler diekstrak ke tools/poppler. Program pemasang resmi Ghostscript 64-bit diunduh dan dijalankan secara terpisah."},
            {"Poppler is unpacked into tools/poppler. Ghostscript's official 64-bit installer is downloaded and launched separately.", "Poppler ditempatkan di tools/poppler. Program pemasang resmi Ghostscript 64-bit diunduh dan dijalankan secara terpisah."},
            {"The updater downloads files into the application folder. Use these buttons only when the network connection is stable.", "Fitur pembaruan mengunduh berkas ke folder aplikasi. Gunakan tombol ini hanya saat koneksi internet stabil."},
            {"Output: [download folder]/PDF_Tools. Tools that are not available can be downloaded from Settings > PDF Dependencies.", "Keluaran: [folder unduhan]/PDF_Tools. Alat yang belum tersedia dapat diunduh melalui Pengaturan > Dependensi PDF."},
            {"Concurrency limits apply without recreating the worker pool. A limit of 2 is a balanced choice for most connections.", "Batas jumlah tugas bersamaan diterapkan tanpa membuat ulang kumpulan pekerja. Batas 2 umumnya seimbang untuk sebagian besar koneksi."},
            {"Tips: if a task fails, open Queue & History, select Log to review the cause, then use Retry after fixing the issue.", "Kiat: jika tugas gagal, buka Antrean & Riwayat, pilih Log untuk meninjau penyebabnya, lalu gunakan Coba lagi setelah masalah diperbaiki."},
            {"Updater downloads into the application folder. Use these buttons only when the network connection is stable.", "Fitur pembaruan mengunduh berkas ke folder aplikasi. Gunakan tombol ini hanya saat koneksi internet stabil."},
            {"Concurrency limits apply without recreating the worker pool. A limit of 2 is balanced for most connections.", "Batas jumlah tugas bersamaan diterapkan tanpa membuat ulang kumpulan pekerja. Batas 2 umumnya seimbang untuk sebagian besar koneksi."},
            {"Output: [download folder]/PDF_Tools. Unavailable tools can be downloaded from Settings > PDF Dependencies.", "Keluaran: [folder unduhan]/PDF_Tools. Alat yang belum tersedia dapat diunduh melalui Pengaturan > Dependensi PDF."},
            {"System tray is enabled. Close/minimize the window to hide the app; right-click the tray icon to exit.", "Area notifikasi diaktifkan. Tutup atau minimalkan jendela untuk menyembunyikan aplikasi; klik kanan ikon area notifikasi untuk keluar."},
            {"Downloading requires internet access. Downloader tasks can be cancelled from Queue & History.", "Pengunduhan memerlukan akses internet. Tugas unduhan dapat dibatalkan melalui Antrean & Riwayat."},
            {"Failed to run ffmpeg.exe. Make sure FFmpeg is available in the application folder or PATH.", "Gagal menjalankan ffmpeg.exe. Pastikan FFmpeg tersedia di folder aplikasi atau PATH."},
            {"Ghostscript was not found. Open Settings > PDF Dependencies to download the installer.", "Ghostscript tidak ditemukan. Buka Pengaturan > Dependensi PDF untuk mengunduh program pemasang."},
            {"The Ghostscript installer was queued. Complete the installation wizard when it opens.", "Installer Ghostscript ditambahkan ke antrean. Selesaikan panduan instalasi saat terbuka."},
            {"Encoding presets apply to H.264/HEVC; faster presets usually produce larger files.", "Prasetel penyandian berlaku untuk H.264/HEVC; prasetel yang lebih cepat biasanya menghasilkan berkas yang lebih besar."},
            {"The TikTok Downloader is under development and is intentionally disabled for now.", "Pengunduh TikTok masih dalam pengembangan dan untuk saat ini sengaja dinonaktifkan."},
            {"Compress, merge, split, extract text/images, inspect metadata, and render pages.", "Kompres, gabungkan, pisahkan, ekstrak teks/gambar, periksa metadata, dan render halaman."},
            {"Cancel queued/running tasks, retry failures, inspect logs, and clean up history.", "Batalkan tugas yang mengantre atau sedang berjalan, ulangi tugas yang gagal, periksa log, dan bersihkan riwayat."},
            {"Failed to run yt-dlp.exe. Make sure the file exists in the application folder.", "Gagal menjalankan yt-dlp.exe. Pastikan file tersedia di folder aplikasi."},
            {"The official 64-bit Ghostscript installer was not found in the latest release.", "Program pemasang resmi Ghostscript 64-bit tidak ditemukan pada rilis terbaru."},
            {"Separate flags with spaces; use quotation marks for values containing spaces.", "Pisahkan opsi dengan spasi; gunakan tanda kutip untuk nilai yang mengandung spasi."},
            {"The package was downloaded, but pdfimages.exe was not found after extraction.", "Paket berhasil diunduh, tetapi pdfimages.exe tidak ditemukan setelah diekstrak."},
            {"The video codec was changed to libx264 because scaling requires re-encoding.", "Codec video diubah menjadi libx264 karena penskalaan memerlukan encoding ulang."},
            {"Failed to save settings.ini. Make sure the application folder is writable.", "Gagal menyimpan settings.ini. Pastikan folder aplikasi dapat ditulisi."},
            {"Bitrate only affects MP3, M4A, and AAC. FLAC and WAV are always lossless.", "Laju bit hanya memengaruhi MP3, M4A, dan AAC. FLAC dan WAV tidak kehilangan kualitas."},
            {"The latest version could not be verified; check your internet connection.", "Versi terbaru tidak dapat diverifikasi. Periksa koneksi internet Anda."},
            {"The TikTok Downloader is under development and is intentionally disabled for now.", "Pengunduh TikTok masih dalam pengembangan dan untuk saat ini sengaja dinonaktifkan."},
            {"Follow the Windows installer wizard. When complete, refresh the status.", "Ikuti panduan installer Windows. Setelah selesai, perbarui statusnya."},
            {"No results. Check the song name, yt-dlp, or your internet connection.", "Tidak ada hasil. Periksa nama lagu, yt-dlp, atau koneksi internet."},
            {"The output folder follows the application's output directory setting.", "Folder tujuan mengikuti pengaturan lokasi keluaran aplikasi."},
            {"The TikTok Downloader is under development and is not enabled yet.", "TikTok Downloader masih dalam pengembangan dan sengaja belum diaktifkan."},
            {"The TikTok feature is under development and is not available yet.", "Fitur TikTok sedang dalam pengembangan dan belum bisa dipakai."},
            {"Poppler download was added to the queue. Monitor Queue & History.", "Pengunduhan Poppler ditambahkan ke antrean. Pantau Antrean & Riwayat."},
            {"The folder has been changed, but settings.ini could not be saved.", "Direktori berubah, tetapi settings.ini gagal disimpan."},
            {". Install the dependency from Settings, then refresh the status.", ". Pasang dependensi melalui Pengaturan, lalu perbarui statusnya."},
            {"TikTok Downloader is under development and is not available yet.", "Pengunduh TikTok sedang dikembangkan dan belum tersedia."},
            {"; the limit is 200 per click. Run again for the remaining items", "; batas 200 per klik, jalankan lagi untuk sisanya"},
            {"Install the dependency from Settings, then refresh the status.", "Pasang dependensi melalui Pengaturan, lalu perbarui statusnya."},
            {"One place for downloads, media conversion, and PDF utilities.", "Satu tempat untuk unduhan, konversi media, dan alat bantu PDF."},
            {"Batch conversion, codec presets, and safer process handling.", "Konversi massal, prasetel kodek, dan penanganan proses yang lebih aman."},
            {" task(s) removed from history (completed/failed/cancelled).", " task selesai/gagal dihapus dari riwayat."},
            {"The SHA-256 hash did not match; the installer was rejected.", "Hash SHA-256 tidak cocok; installer ditolak."},
            {"Conversion output is saved in the FFmpeg_Output subfolder.", "Hasil konversi disimpan di subdirektori FFmpeg_Output."},
            {"The SHA-256 hash did not match; the archive was rejected.", "Hash SHA-256 tidak cocok; arsip ditolak."},
            {"The folder changed, but settings.ini could not be saved.", "Folder berubah, tetapi settings.ini gagal disimpan."},
            {"Poppler Windows ZIP was not found in the latest release.", "ZIP Poppler untuk Windows tidak ditemukan pada rilis terbaru."},
            {"Input, output, or target format has not been specified.", "Input, output, atau format tujuan belum diisi."},
            {"Cancellation was requested; the process is stopping.", "Pembatalan diminta; proses sedang dihentikan."},
            {"Folder changed, but settings.ini could not be saved.", "Folder berubah, tetapi settings.ini tidak dapat disimpan."},
            {"Failed to save language preference to settings.ini.", "Gagal menyimpan pilihan bahasa ke settings.ini."},
            {"An unknown error occurred while executing the task.", "Terjadi kesalahan yang tidak diketahui saat menjalankan tugas."},
            {"Add files above to create a batch conversion list.", "Tambahkan berkas di atas untuk membuat daftar konversi massal."},
            {"TikTok Downloader is not enabled in this version.", "Pengunduh TikTok belum diaktifkan pada versi ini."},
            {"No new items; all supplied items were duplicates.", "Tidak ada item baru; semua item yang diisi merupakan duplikat."},
            {"Add PDFs for compression, extraction, or merging.", "Tambahkan PDF untuk kompresi, ekstraksi, atau penggabungan."},
            {"%zu item(s) detected (up to 200 items per click).", "%zu item terdeteksi (maksimal 200 item setiap klik)."},
            {"No items could be added. Fill in the list first.", "Tidak ada item yang bisa ditambahkan. Isi daftar terlebih dahulu."},
            {"The input file was not found or cannot be read.", "File input tidak ditemukan atau tidak dapat dibaca."},
            {"There are no tasks in the queue or history yet.", "Belum ada tugas dalam antrean atau riwayat."},
            {"Minimize to system tray when closing/minimizing", "Minimalkan ke area notifikasi saat jendela ditutup atau diminimalkan"},
            {"Check for the latest yt-dlp release on startup", "Periksa rilis yt-dlp terbaru saat aplikasi dimulai"},
            {"Dependency status: Ghostscript %s | Poppler %s", "Status dependensi: Ghostscript %s | Poppler %s"},
            {"Codec or bitrate contains invalid characters.", "Codec atau bitrate mengandung karakter yang tidak valid."},
            {"The PDF file was not found or cannot be read.", "File PDF tidak ditemukan atau tidak dapat dibaca."},
            {"Windows could not open the PDF output folder.", "Windows tidak dapat membuka folder keluaran PDF."},
            {"Windows could not open the dependency folder.", "Windows tidak dapat membuka folder dependensi."},
            {"Cancellation requested; stopping the process.", "Pembatalan diminta; proses sedang dihentikan."},
            {"Poppler pdfimages / pdfunite / pdftotext: %s", "Poppler pdfimages / pdfunite / pdftotext: %s"},
            {"Windows could not open the download folder.", "Windows tidak dapat membuka folder unduhan."},
            {"Input file was not found or cannot be read.", "File input tidak ditemukan atau tidak dapat dibaca."},
            {"Select a PDF file and output folder first.", "Pilih file PDF dan folder output terlebih dahulu."},
            {"The output folder has not been configured.", "Folder output belum dikonfigurasi."},
            {"The task was cancelled before it started.", "Tugas dibatalkan sebelum dimulai."},
            {"Failed to determine the folder location: ", "Gagal menentukan lokasi folder: "},
            {"The Ghostscript installer is ready to run", "Program pemasang Ghostscript siap dijalankan"},
            {"The language change applies immediately.", "Perubahan bahasa langsung diterapkan."},
            {"Select at least two PDF files to merge.", "Pilih setidaknya dua file PDF untuk digabungkan."},
            {"That file is already in the batch list.", "File tersebut sudah ada di daftar batch."},
            {" file(s) added to the conversion queue.", " file dikirim ke antrean konversi."},
            {"Music Search Downloader (yt-dlp Engine)", "Pengunduh Pencarian Musik (Mesin yt-dlp)"},
            {"Failed to open the PDF output folder: ", "Gagal membuka folder PDF output: "},
            {"Failed to open the dependency folder: ", "Gagal membuka folder dependensi: "},
            {"That PDF is already in the batch list.", "PDF tersebut sudah ada di daftar batch."},
            {"There are no finished tasks to remove.", "Belum ada tugas selesai untuk dihapus."},
            {"Search failed due to an unknown error.", "Pencarian gagal karena error yang tidak diketahui."},
            {"Failed to create the download folder: ", "Gagal membuat folder unduhan: "},
            {"Check latest yt-dlp release on startup", "Periksa rilis yt-dlp terbaru saat aplikasi dimulai"},
            {"Poppler pdfimages (extract images): %s", "Poppler pdfimages (ekstrak gambar): %s"},
            {"TikTok Video Downloader (No Watermark)", "Pengunduh Video TikTok (Tanpa Tanda Air)"},
            {"YouTube Advanced Suite (yt-dlp Engine)", "Paket YouTube Tingkat Lanjut (Mesin yt-dlp)"},
            {"Poppler was successfully installed in ", "Poppler berhasil dipasang di "},
            {"Download Ghostscript 64-bit installer", "Unduh program pemasang Ghostscript 64-bit"},
            {"Failed to create PDF output folder: ", "Gagal membuat folder output PDF: "},
            {"PDF operation cancelled by the user.", "Operasi PDF dibatalkan oleh pengguna."},
            {"Enter an artist or song title first.", "Masukkan nama artis atau judul lagu terlebih dahulu."},
            {"Poppler pdftotext (extract text): %s", "Poppler pdftotext (ekstrak teks): %s"},
            {"Unknown error while executing task.", "Terjadi kesalahan yang tidak diketahui saat menjalankan tugas."},
            {"The song title is empty or invalid", "Judul lagu kosong atau tidak valid"},
            {"Conversion cancelled by the user.", "Konversi dibatalkan oleh pengguna."},
            {"Settings were saved successfully.", "Pengaturan berhasil disimpan."},
            {"Failed to create output folder: ", "Gagal membuat folder output: "},
            {"Split every page to separate PDF", "Pisahkan setiap halaman menjadi PDF terpisah"},
            {"PDF operation cancelled by user.", "Operasi PDF dibatalkan oleh pengguna."},
            {"DPI must be between 72 and 600.", "DPI harus antara 72 dan 600."},
            {"Ghostscript (PDF compress): %s", "Ghostscript (kompresi PDF): %s"},
            {"Custom yt-dlp Flags (Advanced)", "Opsi Khusus yt-dlp (Lanjutan)"},
            {"Download Ghostscript installer", "Unduh program pemasang Ghostscript"},
            {"Song title is empty or invalid", "Judul lagu kosong atau tidak valid"},
            {"Retry was added to the queue.", "Retry dimasukkan ke antrean."},
            {"Download Audio Only (Extract)", "Unduh Audio Saja (Ekstrak)"},
            {"Show PDF metadata (Queue log)", "Tampilkan metadata PDF (log antrean)"},
            {"Settings & Dependency Manager", "Pengaturan & Pengelola Dependensi"},
            {"yt-dlp is already up to date.", "yt-dlp sudah menggunakan versi terbaru."},
            {"Conversion cancelled by user.", "Konversi dibatalkan oleh pengguna."},
            {"Failed to save settings.ini.", "Gagal menyimpan settings.ini."},
            {"Poppler pdfunite (merge): %s", "Poppler pdfunite (gabung): %s"},
            {"Settings saved successfully.", "Pengaturan berhasil disimpan."},
            {"Download / Update yt-dlp.exe", "Unduh / Perbarui yt-dlp.exe"},
            {"Unsupported output format: ", "Format output tidak didukung: "},
            {"Invalid compression preset.", "Preset kompresi tidak valid."},
            {"The folder path is invalid.", "Lokasi folder tidak valid."},
            {"No tasks match this filter.", "Tidak ada tugas yang cocok dengan filter ini."},
            {"Encoder Speed / Compression", "Kecepatan Penyandi / Kompresi"},
            {"Run tool for all batch PDFs", "Jalankan alat untuk semua PDF dalam daftar"},
            {" item(s) added to the queue", " item ditambahkan ke antrean"},
            {"Encoder speed / compression", "Kecepatan encoder / kompresi"},
            {"Showing %zu of %zu task(s).", "Menampilkan %zu dari %zu tugas."},
            {"Select a media file first.", "Pilih file media terlebih dahulu."},
            {"Open PDF dependency folder", "Buka Folder Dependensi PDF"},
            {"Embed Thumbnail into Audio", "Sematkan Gambar Mini ke Audio"},
            {"Video Quality / Resolution", "Kualitas / Resolusi Video"},
            {"Download & Embed Subtitles", "Unduh dan Sematkan Takarir"},
            {"Merge PDFs from batch list", "Gabungkan PDF dari daftar batch"},
            {"Batch conversion: %zu file", "Konversi massal: %zu berkas"},
            {"Download / Install Poppler", "Unduh / Pasang Poppler"},
            {"Download / install Poppler", "Unduh / pasang Poppler"},
            {"Failed to create folder: ", "Gagal membuat folder: "},
            {"Download output directory", "Folder tujuan unduhan"},
            {"Latest yt-dlp version: %s", "Versi yt-dlp terbaru: %s"},
            {"Retry added to the queue.", "Tugas ditambahkan kembali ke antrean."},
            {"FFmpeg exited with code ", "FFmpeg berhenti dengan kode "},
            {"System tray is disabled.", "Area notifikasi dinonaktifkan."},
            {"Unable to start search: ", "Tidak dapat memulai pencarian: "},
            {"Select a PDF file first.", "Pilih file PDF terlebih dahulu."},
            {"Opus (convert if needed)", "Opus (konversi jika diperlukan)"},
            {"Render every page to PNG", "Render setiap halaman ke PNG"},
            {"Batch Download from List", "Pengunduhan Massal dari Daftar"},
            {"Install / Update Poppler", "Pasang / Perbarui Poppler"},
            {"Clear all finished tasks", "Hapus semua tugas yang selesai"},
            {"Download / Update FFmpeg", "Unduh / Perbarui FFmpeg"},
            {"Choose a download folder", "Pilih folder unduhan"},
            {"Allow Playlist Download", "Izinkan Pengunduhan Daftar Putar"},
            {"Smallest file (/screen)", "File terkecil (/screen)"},
            {"High quality (/printer)", "Kualitas tinggi (/printer)"},
            {"Convert all batch files", "Konversi Semua Berkas dalam Daftar"},
            {"Compress all batch PDFs", "Kompres Semua PDF dalam Daftar"},
            {"Extract images from all", "Ekstrak Gambar dari Semua PDF"},
            {"Queue Manager & History", "Pengelola Antrean & Riwayat"},
            {". Review the log above.", ". Periksa log di atas."},
            {"All In One Tool by A3V", "All In One Tool by A3V"},
            {"Choose download folder", "Pilih folder download"},
            {"Unknown audio format: ", "Format audio tidak dikenal: "},
            {"FFmpeg Media Converter", "Konverter Media FFmpeg"},
            {"Start YouTube Download", "Mulai Mengunduh dari YouTube"},
            {"Invalid audio bitrate", "Bitrate audio tidak valid"},
            {"Merged PDF saved to: ", "PDF gabungan disimpan: "},
            {"Poppler pdfimages: %s", "Poppler pdfimages: %s"},
            {"Best Available (Best)", "Terbaik yang tersedia (Best)"},
            {" duplicate(s) skipped", " duplikat dilewati"},
            {"Run selected PDF tool", "Jalankan tool PDF yang dipilih"},
            {"Use modern dark theme", "Gunakan tema gelap modern"},
            {"Searching YouTube...", "Sedang mencari di YouTube..."},
            {"Additional PDF tools", "Alat PDF Tambahan"},
            {"Installed / detected", "Terpasang / terdeteksi"},
            {"Video / Playlist URL", "URL Video / Daftar Putar"},
            {"Prepress (/prepress)", "Pra-cetak (/prepress)"},
            {"Open download folder", "Buka folder unduhan"},
            {"Convert current file", "Konversi Berkas Saat Ini"},
            {"installed / detected", "terpasang / terdeteksi"},
            {"192 kbps (Standard)", "192 kbps (Standar)"},
            {"Original Resolution", "Resolusi asli"},
            {"Fastest (ultrafast)", "Paling cepat (ultrafast)"},
            {"Smaller file (slow)", "Ukuran file lebih kecil (slow)"},
            {"PDF Extract Images:", "Ekstrak Gambar PDF:"},
            {"Download yt-dlp.exe", "Unduh yt-dlp.exe"},
            {"Batch list: %zu PDF", "Daftar PDF: %zu berkas"},
            {"Extract text to TXT", "Ekstrak teks ke TXT"},
            {"Artist - Song Title", "Artis - Judul Lagu"},
            {"Media Converter Pro", "Konverter Media Pro"},
            {"Poppler dependency", "Dependensi Poppler"},
            {"Open output folder", "Buka Folder Keluaran"},
            {"Compression preset", "Prasetel Kompresi"},
            {"Balanced (medium)", "Seimbang (medium)"},
            {"Portable binaries", "Berkas biner portabel"},
            {"PDF Extract Text:", "Ekstrak Teks PDF:"},
            {"Task log #%d — %s", "Log tugas #%d — %s"},
            {"Refresh PDF tools", "Perbarui status alat PDF"},
            {"TikTok Downloader", "Pengunduh TikTok"},
            {"Balanced (/ebook)", "Seimbang (/ebook)"},
            {"Check tool status", "Periksa status alat"},
            {"Dependency status", "Status dependensi"},
            {"Add to batch list", "Tambahkan ke Daftar Konversi Massal"},
            {"File not found: ", "File tidak ditemukan: "},
            {"PDF Split Pages:", "Pisahkan Halaman PDF:"},
            {"Video Resolution", "Resolusi Video"},
            {"Concurrent tasks", "Tugas bersamaan"},
            {"Choose folder...", "Pilih folder..."},
            {"YouTube Advanced", "YouTube Lanjutan"},
            {"Add all to queue", "Tambahkan semua ke antrean"},
            {"Video resolution", "Resolusi video"},
            {"Add PDF to batch", "Tambahkan PDF ke Daftar"},
            {"Merge batch PDFs", "Gabungkan PDF batch"},
            {"PDF Dependencies", "Dependensi PDF"},
            {"Text saved to: ", "Teks disimpan: "},
            {"Search failed: ", "Pencarian gagal: "},
            {"320 kbps (Best)", "320 kbps (Terbaik)"},
            {"256 kbps (High)", "256 kbps (Tinggi)"},
            {"Fast (veryfast)", "Cepat (veryfast)"},
            {"FFmpeg Convert:", "Konversi FFmpeg:"},
            {"PDF Render PNG:", "Render PDF ke PNG:"},
            {"PDF Dependency:", "Dependensi PDF:"},
            {"Download FFmpeg", "Unduh FFmpeg"},
            {"Ghostscript: %s", "Ghostscript: %s"},
            {"Download TikTok", "Unduh TikTok"},
            {"Input File Path", "Lokasi Berkas Masukan"},
            {"Task Name / URL", "Nama tugas / URL"},
            {"PDF Tools Suite", "Paket Alat PDF"},
            {"Queue & History", "Antrean & Riwayat"},
            {"Input file path", "Path file input"},
            {"Open PDF output", "Buka Keluaran PDF"},
            {"Task name / URL", "Nama tugas / URL"},
            {"Close log panel", "Tutup panel log"},
            {"(no output yet)", "(belum ada output)"},
            {"Download folder", "Folder unduhan"},
            {"Failed to run ", "Gagal menjalankan "},
            {"Refresh status", "Cek ulang status"},
            {"128 kbps (Low)", "128 kbps (Rendah)"},
            {"yt-dlp.exe: %s", "yt-dlp.exe: %s"},
            {"Task completed", "Tugas selesai"},
            {"Task cancelled", "Tugas dibatalkan"},
            {"Batch Download", "Unduhan Massal"},
            {"Best Available", "Terbaik yang tersedia"},
            {"Extract images", "Ekstrak gambar"},
            {"PDF Compress:", "Kompresi PDF:"},
            {"PDF file path", "Lokasi Berkas PDF"},
            {"Target Format", "Format Tujuan"},
            {"Audio Bitrate", "Laju Bit Audio"},
            {"Video Quality", "Kualitas Video"},
            {"Quick actions", "Aksi cepat"},
            {"Target format", "Format target"},
            {"Save settings", "Simpan pengaturan"},
            {"Apply folder", "Terapkan folder"},
            {"Music Search", "Pencarian Musik"},
            {"Audio Format", "Format audio"},
            {"not detected", "tidak terdeteksi"},
            {"Compress PDF", "Kompres PDF"},
            {"Invalid URL", "URL tidak valid"},
            {"Exception: ", "Exception: "},
            {"Video (mp4)", "Video (mp4)"},
            {"Download As", "Unduh Sebagai"},
            {"Task failed", "Tugas gagal"},
            {"COMING SOON", "SEGERA HADIR"},
            {"Video Codec", "Kodek Video"},
            {"Video codec", "Codec video"},
            {"Clear batch", "Kosongkan Daftar"},
            {"Stopping...", "Menghentikan..."},
            {"Media Files", "File media"},
            {"PDF failed", "PDF gagal"},
            {"Audio FLAC", "Audio FLAC"},
            {"PDF Merge:", "Gabungkan PDF:"},
            {"yt-dlp: %s", "yt-dlp: %s"},
            {"FFmpeg: %s", "FFmpeg: %s"},
            {"TikTok URL", "URL TikTok"},
            {"Cancelling", "Membatalkan"},
            {"Clear list", "Kosongkan Daftar"},
            {"Waiting...", "Menunggu..."},
            {"Running...", "Berjalan..."},
            {"Select all", "Pilih semua"},
            {"Audio MP3", "Audio MP3"},
            {"Audio M4A", "Audio M4A"},
            {"Audio WAV", "Audio WAV"},
            {"PDF Info:", "Info PDF:"},
            {"Dashboard", "Dasbor"},
            {"PDF Tools", "Alat PDF"},
            {"Completed", "Selesai"},
            {"Cancelled", "Dibatalkan"},
            {"not found", "tidak ditemukan"},
            {"Browse...", "Jelajahi..."},
            {"Operation", "Operasi"},
            {"All tasks", "Semua tugas"},
            {"All Files", "Semua file"},
            {"PDF Files", "File PDF"},
            {"YouTube:", "YouTube:"},
            {"Settings", "Pengaturan"},
            {"Progress", "Progres"},
            {"Download", "Unduh"},
            {"detected", "terdeteksi"},
            {"Duration", "Durasi"},
            {"Copy log", "Salin log"},
            {"Language", "Bahasa"},
            {"Channel", "Kanal"},
            {"%d task", "%d tugas"},
            {"Running", "Berjalan"},
            {"150 DPI", "150 DPI"},
            {"200 DPI", "200 DPI"},
            {"300 DPI", "300 DPI"},
            {"Music:", "Musik:"},
            {"Browse", "Jelajahi"},
            {"Queued", "Dalam antrean"},
            {"Filter", "Filter"},
            {"Format", "Format"},
            {"96 DPI", "96 DPI"},
            {"Search", "Cari"},
            {"Action", "Aksi"},
            {"Remove", "Hapus"},
            {"Status", "Status"},
            {"Failed", "Gagal"},
            {"Cancel", "Batal"},
            {"Retry", "Coba lagi"},
            {"Title", "Judul"},
            {"Close", "Tutup"},
            {"Exit", "Keluar"},
            {"N/A", "N/A"},
            {"Log", "Log"},
            {"; ", "; "},
            // Compatibility aliases for legacy UI literals. These are intentionally additional
            // source forms so older Indonesian labels/log messages still localize correctly.
            {"Open download folder", "Buka folder unduhan"},
            {"Check tool status", "Periksa status alat"},
            {"Bitrate only affects MP3, M4A, and AAC. FLAC and WAV are always lossless.", "Laju bit hanya memengaruhi MP3, M4A, dan AAC. FLAC dan WAV tidak kehilangan kualitas."},
            {"Downloading requires internet access. Downloader tasks can be cancelled from Queue & History.", "Pengunduhan memerlukan akses internet. Tugas unduhan dapat dibatalkan melalui Antrean & Riwayat."},
            {"Separate flags with spaces; use quotation marks for values containing spaces.", "Pisahkan opsi dengan spasi; gunakan tanda kutip untuk nilai yang mengandung spasi."},
            {"Conversion output is saved in the FFmpeg_Output subfolder.", "Hasil konversi disimpan di subdirektori FFmpeg_Output."},
            {"One place for downloads, media conversion, and PDF utilities.", "Satu tempat untuk unduhan, konversi media, dan alat bantu PDF."},
            {"Add PDFs for compression, extraction, or merging.", "Tambahkan PDF untuk kompresi, ekstraksi, atau penggabungan."},
            {"Tips: if a task fails, open Queue & History, select Log to review the cause, then use Retry after fixing the issue.", "Kiat: jika tugas gagal, buka Antrean & Riwayat, pilih Log untuk meninjau penyebabnya, lalu gunakan Coba lagi setelah masalah diperbaiki."},
            {"The latest version could not be verified; check your internet connection.", "Versi terbaru belum dapat diverifikasi; cek koneksi internet."},
            {"Latest yt-dlp version: %s", "Versi yt-dlp terbaru: %s"},
            {"yt-dlp is already up to date.", "yt-dlp sudah versi terbaru."},
            {"The TikTok Downloader is under development and is intentionally disabled for now.", "Pengunduh TikTok masih dalam pengembangan dan untuk saat ini sengaja dinonaktifkan."},
            {"Language", "Bahasa"},
            {"Download output directory", "Folder tujuan unduhan"},
            {"The output folder has not been configured.", "Folder output belum diatur."},
            {"Task cancelled", "Tugas dibatalkan"},
            {"The task was cancelled before it started.", "Task dibatalkan sebelum dijalankan."},
            {"Cancellation requested; stopping the process.", "Pembatalan diminta; proses sedang dihentikan."},
            {"Retry added to the queue.", "Retry dimasukkan ke antrean."},
            {"Windows could not open the dependency folder.", "Windows tidak dapat membuka folder dependency."},
            {"Windows could not open the download folder.", "Windows tidak dapat membuka folder unduhan."},
            {"The TikTok Downloader is not enabled in this version.", "Pengunduh TikTok tidak diaktifkan pada versi ini."},
            {"The TikTok Downloader is not available in this version; the feature is intentionally disabled.", "Pengunduh TikTok tidak tersedia pada versi ini; fitur ini sengaja dinonaktifkan."},
            {"The output folder has not been configured.", "Folder keluaran belum diatur."},
            {"PDF file was not found or could not be read.", "File PDF tidak ditemukan atau tidak dapat dibaca."},
            {"Select a PDF file and output folder first.", "Pilih file PDF dan folder keluaran terlebih dahulu."},
            {"Failed to create PDF output folder: ", "Gagal membuat folder keluaran PDF: "},
            {"No items could be added. Fill in the list first.", "Tidak ada item yang dapat ditambahkan. Isi daftar terlebih dahulu."},
            {"No new items; all supplied items were duplicates.", "Tidak ada item baru; semua item yang diberikan merupakan duplikat."},
            {"Enter an artist or song title first.", "Masukkan nama artis atau judul lagu terlebih dahulu."},
            {" completed/failed task(s) removed from history.", " tugas selesai/gagal dihapus dari riwayat."},
            {"Searching for the latest Poppler release", "Mencari rilis Poppler terbaru"},
            {"Windows Poppler ZIP was not found in the latest release.", "ZIP Poppler Windows tidak ditemukan pada rilis terbaru."},
            {"Downloading the Poppler package", "Mengunduh paket Poppler"},
            {"Poppler SHA-256 hash mismatch; the archive was rejected.", "Hash SHA-256 Poppler tidak cocok; arsip ditolak."},
            {"Extracting and verifying the package", "Mengekstrak dan memverifikasi paket"},
            {"The package was downloaded, but pdfimages.exe was not found after extraction.", "Paket berhasil diunduh, tetapi pdfimages.exe tidak ditemukan setelah diekstrak."},
            {"Poppler was successfully installed in ", "Poppler berhasil dipasang di "},
            {"Searching for the official Ghostscript installer", "Mencari installer resmi Ghostscript"},
            {"The 64-bit Ghostscript installer was not found in the latest official release.", "Installer Ghostscript 64-bit tidak ditemukan pada rilis resmi terbaru."},
            {"Downloading the Ghostscript installer", "Mengunduh installer Ghostscript"},
            {"Ghostscript SHA-256 hash mismatch; the installer was rejected.", "Hash SHA-256 Ghostscript tidak cocok; installer ditolak."},
            {"Installer download complete; opening the setup wizard", "Pengunduhan installer selesai; membuka panduan instalasi"},
            {"Official installer launched: ", "Installer resmi dijalankan: "},
            {"Follow the Windows installer wizard. When finished, click Refresh status.", "Ikuti panduan instalasi Windows. Setelah selesai, klik Perbarui status."},
            {"The Ghostscript installer is ready to launch", "Installer Ghostscript siap dijalankan"},
            {"Waiting...", "Menunggu..."},
            {"Running...", "Berjalan..."},
            {"Failed", "Gagal"},
            {"Cancelled", "Dibatalkan"},
            {"Stopping...", "Menghentikan..."},
            {"Duration", "Durasi"},
            {" exited with code ", " keluar dengan kode "},
            {"Downloading ", "Mengunduh "},
            {"There are no completed tasks to remove.", "Tidak ada tugas selesai yang dapat dihapus."},
            {"Music: ", "Musik: "},
            {"TikTok: ", "TikTok: "},
            {"FFmpeg Convert: ", "Konversi FFmpeg: "},
            {"FFmpeg Convert", "Konversi FFmpeg"},
            {"PDF Compress: ", "Kompresi PDF: "},
            {"PDF Extract Images: ", "Ekstrak Gambar PDF: "},
            {"PDF Extract Text: ", "Ekstrak Teks PDF: "},
            {"PDF Info: ", "Info PDF: "},
            {"PDF Split Pages: ", "Pisahkan Halaman PDF: "},
            {"PDF Render PNG: ", "Render PDF ke PNG: "},
            {"PDF Merge: ", "Gabungkan PDF: "},
            {"Download yt-dlp.exe", "Unduh yt-dlp.exe"},
            {"Download FFmpeg", "Unduh FFmpeg"},
            {"That file is already in the batch list.", "File tersebut sudah ada dalam daftar massal."},
            {"That PDF is already in the batch list.", "PDF tersebut sudah ada dalam daftar massal."},
            {"Select a media file first.", "Pilih file media terlebih dahulu."},
            {"Select a PDF file first.", "Pilih file PDF terlebih dahulu."},
            {"Folder changed, but settings.ini could not be saved.", "Folder berubah, tetapi settings.ini tidak dapat disimpan."},
            {"Review the log above.", "Periksa log di atas."},
            {"Exception: ", "Pengecualian: "},
            {"An unknown error occurred while executing the task.", "Terjadi kesalahan yang tidak diketahui saat menjalankan tugas."},
            {" PDF file(s) queued for the selected operation.", " file PDF ditambahkan ke antrean untuk operasi yang dipilih."},
            {" PDF file(s) queued for compression.", " file PDF ditambahkan ke antrean untuk dikompresi."},
            {" PDF file(s) queued for image extraction.", " file PDF ditambahkan ke antrean untuk ekstraksi gambar."},
            {"Poppler was added to the download queue. Monitor progress and logs in Queue & History.", "Poppler ditambahkan ke antrean unduhan. Pantau progres dan log di Antrean & Riwayat."},
            {"The official Ghostscript installer was added to the queue. Follow the installation wizard after downloading.", "Installer resmi Ghostscript ditambahkan ke antrean. Ikuti panduan instalasi setelah diunduh."},
            {"Permission denied", "Akses ditolak"},
            {"Access is denied.", "Akses ditolak."},
            {"Access denied", "Akses ditolak"},
            {"No such file or directory", "Berkas atau direktori tidak ditemukan"},
            {"File or directory not found", "Berkas atau direktori tidak ditemukan"},
            {"The system cannot find the path specified.", "Sistem tidak dapat menemukan jalur yang ditentukan."},
            {"Invalid argument", "Argumen tidak valid"},
        };
        return phrases;
    }

    inline std::string Text(const std::string& source) {
        const bool indonesian = Settings::getInstance().language == "id-ID";
        using Entry = std::pair<std::string, std::string>;
        // Group by first source character so long logs can be translated without repeatedly
        // searching every dictionary entry. Translated output is never scanned again.
        static const auto tables = [] {
            std::pair<std::map<char, std::vector<Entry>>, std::map<char, std::vector<Entry>>> result;
            for (const Pair& p : Phrases()) {
                const std::string en = p.en ? p.en : "";
                const std::string id = p.id ? p.id : "";
                if (!en.empty() && en != id) {
                    result.first[en.front()].emplace_back(en, id);
                    result.second[id.front()].emplace_back(id, en);
                }
            }
            auto sortBuckets = [](auto& table) {
                for (auto& bucket : table) {
                    std::stable_sort(bucket.second.begin(), bucket.second.end(),
                        [](const Entry& a, const Entry& b) { return a.first.size() > b.first.size(); });
                }
            };
            sortBuckets(result.first);
            sortBuckets(result.second);
            return result;
        }();

        const auto& table = indonesian ? tables.first : tables.second;
        const auto isWordChar = [](char ch) {
            const unsigned char c = static_cast<unsigned char>(ch);
            return std::isalnum(c) != 0 || ch == '_';
        };
        std::string output;
        output.reserve(source.size() + 32);
        size_t pos = 0;
        while (pos < source.size()) {
            bool replaced = false;
            const auto bucket = table.find(source[pos]);
            if (bucket != table.end()) {
                for (const Entry& entry : bucket->second) {
                    if (entry.first.size() <= source.size() - pos &&
                        source.compare(pos, entry.first.size(), entry.first) == 0) {
                        const size_t end = pos + entry.first.size();
                        const bool startsWithWord = isWordChar(entry.first.front());
                        const bool endsWithWord = isWordChar(entry.first.back());
                        if (startsWithWord && pos > 0 && isWordChar(source[pos - 1])) continue;
                        if (endsWithWord && end < source.size() && isWordChar(source[end])) continue;
                        output += entry.second;
                        pos += entry.first.size();
                        replaced = true;
                        break;
                    }
                }
            }
            if (!replaced) output.push_back(source[pos++]);
        }
        return output;
    }

    inline const char* L(const char* text) {
        // Use stable cached storage: several L() calls may be arguments to one ImGui call.
        static std::map<std::string, std::string> cache;
        static std::mutex cacheMutex;
        const std::string source = text ? text : "";
        const std::string key = Settings::getInstance().language + "\n" + source;
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto it = cache.find(key);
        if (it == cache.end()) it = cache.emplace(key, Text(source)).first;
        return it->second.c_str();
    }

    bool ImGuiComboBridge(const char* label, int* currentItem, const char* const items[], int itemCount,
                          int popupMaxHeightInItems);

    inline bool Combo(const char* label, int* currentItem, const char* const items[], int itemCount,
                      int popupMaxHeightInItems = -1) {
        std::vector<std::string> strings;
        std::vector<const char*> localized;
        strings.reserve(static_cast<size_t>(itemCount));
        localized.reserve(static_cast<size_t>(itemCount));
        for (int i = 0; i < itemCount; ++i) strings.push_back(Text(items[i] ? items[i] : ""));
        for (const auto& item : strings) localized.push_back(item.c_str());
        return ImGuiComboBridge(label, currentItem, localized.data(), itemCount, popupMaxHeightInItems);
    }

}
