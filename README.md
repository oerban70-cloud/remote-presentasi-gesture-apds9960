# Remote Presentasi Gesture Tangan — ESP32 + APDS9960 + Bluetooth

Gerakkan tangan di atas sensor, slide presentasi berpindah sendiri — tanpa
menyentuh mouse atau keyboard. Sensor gesture APDS9960 membaca arah gerakan
tangan, ESP32 mengubahnya menjadi tombol keyboard dan mengirimkannya lewat
Bluetooth Low Energy (BLE HID) ke laptop.

Video penjelasan (60 detik):
https://www.youtube.com/shorts/yiMMBzSnquQ

## Pemetaan gesture

| Gerakan tangan | Tombol keyboard | Efek di presentasi |
|---|---|---|
| Geser kanan | PageDown | Slide berikutnya |
| Geser kiri | PageUp | Slide sebelumnya |
| Geser atas | Volume Up | Volume naik |
| Geser bawah | Volume Down | Volume turun |
| Dekat (mendekat ke sensor) | F5 | Mulai presentasi |
| Jauh (menjauh dari sensor) | Esc | Akhiri presentasi |

LED onboard ESP32 (GPIO2) berkedip 150 ms setiap kali satu gesture terkirim.

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat, Bluetooth BLE HID |
| APDS9960 | Sensor gesture I2C (alamat 0x39) |
| Laptop | Penerima keyboard Bluetooth (pairing sekali) |

## Wiring

| Dari | Ke |
|---|---|
| APDS9960 VIN | ESP32 3V3 |
| APDS9960 GND | ESP32 GND |
| APDS9960 SDA | ESP32 GPIO21 |
| APDS9960 SCL | ESP32 GPIO22 |
| APDS9960 INT | Tidak dipakai (polling tiap 100 ms) |
| USB 5V | ESP32 VIN 5V |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

Sensor APDS9960 punya empat fotodioda arah (atas, bawah, kiri, kanan) di
bawah satu LED inframerah. Saat tangan bergerak di atas sensor — jangkauan
efektif 5 sampai 20 cm — sensor menghitung arah gerakan dari urutan
fotodioda yang tertutup bayangan tangan. ESP32 membaca hasilnya tiap 100
milidetik lewat I2C; kalau ada gesture baru dan jeda 400 milidetik sejak
gesture sebelumnya sudah lewat, ESP32 mengirim satu laporan HID: tombol
keyboard biasa (PageUp, PageDown, F5, Esc) lewat laporan keyboard, atau
tombol media (Volume Up, Volume Down) lewat laporan consumer control.
Laptop yang sudah di-pairing menerima ESP32 sebagai keyboard Bluetooth
biasa — tidak perlu aplikasi tambahan di laptop. Kalau laptop belum
terhubung, ESP32 tidak mengirim apa-apa; begitu terputus, ESP32 mulai
advertising lagi supaya bisa di-pairing ulang.

## Konfigurasi

| Pengaturan | Nilai | Keterangan |
|---|---|---|
| `INTERVAL_BACA_MS` | 100 ms | Baca gesture tiap 100 ms |
| `JEDA_ANTAR_GESTURE_MS` | 400 ms | Satu gerakan tidak terkirim dua kali |
| `DURASI_KEDIP_MS` | 150 ms | LED menyala tiap gesture terkirim |
| `NAMA_BLE` | "Remote Presentasi ESP32" | Nama yang muncul di laptop |

## Angka compile terverifikasi

- Board: ESP32 Dev Module, ESP32 core 4.0.0
- Sketch: 1.160.797 byte (88% dari 1.310.720 byte)
- RAM: 43.936 byte (13% dari 327.680 byte)
- Terverifikasi compile dengan arduino-cli 1.6.0 pada 4 Des 2026

## Library

- SparkFun APDS9960 RGB and Gesture Sensor 1.4.2 — ada di folder
  `libraries/` (ekstrak ZIP-nya ke folder `libraries` Arduino).
- Bluetooth keyboard dibangun langsung di atas API BLE bawaan ESP32 core
  4.0.0 (`<BLE.h>`, contoh HID_Keyboard / HID_Composite) — library
  BleKeyboard 0.3.0 (T-vK, 2021) TIDAK dipakai karena API lamanya
  (`BLEDevice::init`, `BLEHIDDevice.h` di root) sudah tidak ada di core 4.0.0.

## Lisensi

MIT — lihat [LICENSE](LICENSE).
