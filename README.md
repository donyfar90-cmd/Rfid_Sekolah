# PantauSiswa V2 — firmware ESP32 RFID

Mode uji: data fiktif, perangkat online via Wi-Fi. Satu terminal punya mode masuk ATAU pulang yang ditentukan di portal Admin Sekolah.

**Perubahan versi ini:** WiFi, Device ID, dan Token tidak lagi ditulis di kode. Semuanya diisi lewat halaman web di ESP32 (portal setup) dan disimpan di memori perangkat. Satu file `.bin` yang sama bisa di-flash ke banyak ESP32, dan tidak ada rahasia di repositori maupun di file `.bin`.

## Komponen
- ESP32 DevKit/WROOM, modul RC522 13,56 MHz (SPI), kartu UID 4/7/10 byte. Tidak kompatibel dengan RFID 125 kHz.
- Wi-Fi 2,4 GHz dengan internet serta DNS/NTP.

## Wiring (ESP32 DevKit klasik)
| RC522 | ESP32 |
|---|---|
| SDA/SS | GPIO 5 |
| SCK | GPIO 18 |
| MOSI | GPIO 23 |
| MISO | GPIO 19 |
| RST | GPIO 22 |
| 3.3V | 3V3 |
| GND | GND |
| IRQ | tidak digunakan |

Beri RC522 3,3 V, jangan 5 V. Untuk ESP32-C3/S3 sesuaikan pin di `config.h`.

## Mendapatkan file .bin (otomatis di GitHub)
1. Push repositori ini ke GitHub (branch `main`).
2. Buka tab **Actions** > workflow **Build firmware**. Setelah selesai, unduh artifact **firmware** (berisi `PantauSiswaRFID-esp32-merged.bin`).
3. Untuk rilis tetap: buat tag, misalnya `git tag v1.0.0 && git push origin v1.0.0`. File `.bin` otomatis muncul di halaman **Releases**.

## Flash ke ESP32
File merged ditulis ke alamat `0x0`.
- **Web:** buka https://espressif.github.io/esptool-js/ di Chrome/Edge, Connect, alamat `0x0`, pilih file `.bin`, Program.
- **esptool:** `esptool.py --chip esp32 --baud 460800 write_flash 0x0 PantauSiswaRFID-esp32-merged.bin`

## Setup perangkat (sekali per ESP32)
1. Nyalakan ESP32. Bila belum dikonfigurasi, LED berkedip dan portal setup terbuka tanpa batas waktu. Serial Monitor (115200) menampilkan banner `firmware v2` dan nama WiFi setup tiap 10 detik.
2. Di HP, sambungkan ke WiFi **PantauRFID-XXXX**, password `pantau-setup` (ubah di `config.h` sebelum dipakai luas). Halaman setup terbuka otomatis, atau buka `http://192.168.4.1`.
3. Isi nama dan password WiFi sekolah. Device ID dan Token boleh dikosongkan dulu untuk mode baca UID.
4. Buka Serial Monitor 115200, tap kartu, salin UID. Daftarkan kartu di portal Admin Sekolah > RFID & Perangkat, lalu tambah perangkat (mode masuk/pulang) dan salin ID serta token **sekali**.
5. Tahan tombol **BOOT** selama 3 detik, buka portal lagi, isi Device ID dan Token, Simpan. Perangkat restart.
6. Tap kartu: LED satu kali = sukses, tiga kali = gagal.

Portal juga terbuka otomatis bila WiFi tersimpan gagal tersambung (misalnya password salah) dan menutup sendiri setelah 5 menit. Isian password/token yang dikosongkan berarti memakai nilai tersimpan.

## Build manual (opsional)
Arduino IDE dengan board ESP32 core 3.x, library MFRC522 dan ArduinoJson 7.x. Pilih *ESP32 Dev Module*, lalu **Sketch > Export Compiled Binary** untuk mendapatkan `.merged.bin`.

## Catatan
- Verifikasi TLS selalu aktif. Bila TLS gagal, periksa jam NTP dan rantai CA Supabase di `root_ca.h`.
- Tidak ada antrean offline: bila koneksi gagal, scan ulang setelah pulih.
- UID dapat dikloning atau dititipkan; ini prototipe, bukan sistem akses fisik berjaminan tinggi.
- Belum diuji di ESP32/RC522 fisik maupun dikompilasi pada perangkat pembuat. Build pertama di GitHub Actions akan menjadi uji compile pertama; periksa log bila ada error.
