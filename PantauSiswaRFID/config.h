#pragma once
// Tidak ada rahasia di file ini. WiFi, Device ID, dan Token diisi lewat portal setup di perangkat
// dan disimpan di memori flash (NVS) ESP32, bukan di dalam firmware.
#define SUPABASE_URL "https://zdakombieuvdwxgozjfv.supabase.co"
#define SUPABASE_PUBLISHABLE_KEY "sb_publishable_ZUyhKdOOEtf__4NyPcXYOw_7m-mV_9p"

// Pin RC522 (ESP32 DevKit klasik)
#define RFID_SS_PIN 5
#define RFID_RST_PIN 22
#define RFID_SCK_PIN 18
#define RFID_MISO_PIN 19
#define RFID_MOSI_PIN 23
#define STATUS_LED_PIN 2

// Portal setup
#define SETUP_BUTTON_PIN 0                 // tombol BOOT; tahan 3 detik saat firmware berjalan
#define SETUP_AP_PASSWORD "pantau-setup"   // minimal 8 karakter; ganti sebelum dipakai luas
#define SETUP_HOLD_MS 3000
#define SETUP_TIMEOUT_MS 300000UL          // portal ditutup otomatis setelah 5 menit
