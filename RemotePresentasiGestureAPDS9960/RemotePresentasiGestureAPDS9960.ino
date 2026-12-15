/*
 * Video YouTube (Short): https://www.youtube.com/shorts/yiMMBzSnquQ
 * Channel: Sagalana — https://www.youtube.com/@sagalana8347
 */

// Remote Presentasi Gesture Tangan — ESP32 + APDS9960 + Bluetooth BLE HID
//
// Cara kerja: sensor gesture APDS9960 membaca arah gerakan tangan di atas
// sensor, lalu ESP32 mengirimkannya sebagai tombol keyboard lewat Bluetooth
// Low Energy (BLE HID) ke laptop — jadi tanganmu menjadi remote presentasi
// tanpa menyentuh mouse atau keyboard sama sekali.
//
// Pemetaan gesture -> tombol keyboard:
//   Geser kanan (DIR_RIGHT) -> PageDown  : slide berikutnya
//   Geser kiri  (DIR_LEFT)  -> PageUp    : slide sebelumnya
//   Geser atas  (DIR_UP)    -> Volume Up : volume naik
//   Geser bawah (DIR_DOWN)  -> Volume Down : volume turun
//   Dekat      (DIR_NEAR)  -> F5        : mulai presentasi
//   Jauh       (DIR_FAR)   -> Esc       : akhiri presentasi
// LED onboard (GPIO2) berkedip setiap kali satu gesture terdeteksi dan
// tombol berhasil dikirim, supaya ada umpan balik visual.
//
// Wiring (lihat schematic.png):
//   APDS9960  VIN -> 3V3, GND -> GND, SDA -> GPIO21, SCL -> GPIO22
//   Pin INT sensor tidak dipakai (polling tiap 100 ms, bukan interupsi)
//   Catu: USB 5V ke ESP32 (VIN)
//
// Fakta dari datasheet APDS9960 (Avago/Broadcom):
//   - Sensor gesture, proximity, cahaya ambient, dan warna RGB dalam satu chip
//   - Jangkauan gesture efektif 5 - 20 cm di atas sensor
//   - Antarmuka I2C, alamat default 0x39
//   - Gesture yang dikenali: atas, bawah, kiri, kanan, dekat, jauh
//
// Bluetooth: keyboard BLE HID dibangun langsung di atas API BLE bawaan
// ESP32 core 4.0.0 (<BLE.h>, contoh HID_Keyboard / HID_Composite) —
// library BleKeyboard 0.3.0 (T-vK, 2021) TIDAK dipakai karena API lamanya
// (BLEDevice::init, BLEHIDDevice.h di root) sudah tidak ada di core 4.0.0.
//
// Library yang dipakai:
//   SparkFun APDS9960 RGB and Gesture Sensor 1.4.2 (Library Manager)
// Board: ESP32 Dev Module (esp32:esp32:esp32), ESP32 core 4.0.0

#include <Arduino.h>
#include <cstring>
#include <Wire.h>
#include <SparkFun_APDS9960.h>
#include <BLE.h>
#include <hid/HIDTypes.h>

// ---------- Konfigurasi pin ----------
const int PIN_SDA = 21;        // I2C data (default ESP32)
const int PIN_SCL = 22;        // I2C clock (default ESP32)
const int PIN_LED = 2;         // LED onboard ESP32 DevKit (aktif HIGH)

// ---------- Konfigurasi gesture ----------
const unsigned long INTERVAL_BACA_MS = 100;   // Baca gesture tiap 100 ms
const unsigned long JEDA_ANTAR_GESTURE_MS = 400;  // Jeda supaya satu gerakan tidak terkirim dua kali
const unsigned long DURASI_KEDIP_MS = 150;    // LED menyala 150 ms tiap gesture
const unsigned long JEDA_TEKAN_LEPAS_MS = 50;  // Jeda tekan-lepas tombol HID

// ---------- Bluetooth ----------
const char* NAMA_BLE = "Remote Presentasi ESP32";  // Nama yang muncul di laptop

// ---------- HID: kode tombol (USB HID Usage Page 0x07) ----------
const uint8_t HID_PAGE_DOWN = 0x4E;
const uint8_t HID_PAGE_UP = 0x4B;
const uint8_t HID_F5 = 0x3E;
const uint8_t HID_ESC = 0x29;

// ---------- HID: Report ID ----------
const uint8_t REPORT_ID_KEYBOARD = 1;
const uint8_t REPORT_ID_CONSUMER = 3;

// Tombol consumer (Usage Page 0x0C), satu bit per tombol.
const uint8_t CONSUMER_VOLUME_UP = (1 << 0);
const uint8_t CONSUMER_VOLUME_DOWN = (1 << 1);

// ---------- HID Report Descriptor ----------
// Koleksi 1: keyboard standar 8 byte (modifier, reserved, 6 slot tombol).
// Koleksi 2: consumer control 1 byte (volume naik/turun).
// Disalin dari contoh HID_Composite bawaan ESP32 core 4.0.0.
static const uint8_t DESKRIPTOR_HID[] = {
  USAGE_PAGE(1),      0x01,  // Generic Desktop
  USAGE(1),           0x06,  // Keyboard
  COLLECTION(1),      0x01,  // Application
  REPORT_ID(1),       0x01,
  USAGE_PAGE(1),      0x07,  // Keyboard/Keypad
  USAGE_MINIMUM(1),   0xE0,
  USAGE_MAXIMUM(1),   0xE7,
  LOGICAL_MINIMUM(1), 0x00,
  LOGICAL_MAXIMUM(1), 0x01,
  REPORT_SIZE(1),     0x01,
  REPORT_COUNT(1),    0x08,
  HIDINPUT(1),        0x02,  // Data, Variable, Absolute
  REPORT_COUNT(1),    0x01,
  REPORT_SIZE(1),     0x08,
  HIDINPUT(1),        0x01,  // Constant (reserved)
  REPORT_COUNT(1),    0x06,
  REPORT_SIZE(1),     0x08,
  LOGICAL_MINIMUM(1), 0x00,
  LOGICAL_MAXIMUM(1), 0x65,
  USAGE_PAGE(1),      0x07,
  USAGE_MINIMUM(1),   0x00,
  USAGE_MAXIMUM(1),   0x65,
  HIDINPUT(1),        0x00,  // Data, Array
  END_COLLECTION(0),

  USAGE_PAGE(1),      0x0C,  // Consumer
  USAGE(1),           0x01,  // Consumer Control
  COLLECTION(1),      0x01,  // Application
  REPORT_ID(1),       0x03,
  LOGICAL_MINIMUM(1), 0x00,
  LOGICAL_MAXIMUM(1), 0x01,
  REPORT_SIZE(1),     0x01,
  REPORT_COUNT(1),    0x06,
  USAGE(1),           0xE9,  // Volume Up
  USAGE(1),           0xEA,  // Volume Down
  USAGE(1),           0xE2,  // Mute
  USAGE(1),           0xCD,  // Play/Pause
  USAGE(1),           0xB5,  // Scan Next Track
  USAGE(1),           0xB6,  // Scan Previous Track
  HIDINPUT(1),        0x02,  // Data, Variable, Absolute
  REPORT_SIZE(1),     0x02,
  REPORT_COUNT(1),    0x01,
  HIDINPUT(1),        0x01,  // Constant (padding)
  END_COLLECTION(0)
};

// Format laporan keyboard: [modifier, reserved, tombol1..tombol6].
struct __attribute__((packed)) LaporanKeyboard {
  uint8_t modifier;
  uint8_t reserved;
  uint8_t tombol[6];
};

// Format laporan consumer: 1 byte bitmask tombol media.
struct __attribute__((packed)) LaporanConsumer {
  uint8_t tombol;
};

SparkFun_APDS9960 sensorGesture;

BLECharacteristic laporanInputKeyboard;
BLECharacteristic laporanInputConsumer;
volatile bool perangkatTerhubung = false;

unsigned long waktuBacaTerakhir = 0;
unsigned long waktuGestureTerakhir = 0;
unsigned long waktuLedMenyala = 0;
bool ledMenyala = false;

// Kedipkan LED onboard sekali sebagai tanda gesture terkirim.
void kedipLed() {
  digitalWrite(PIN_LED, HIGH);
  ledMenyala = true;
  waktuLedMenyala = millis();
}

// Matikan LED setelah DURASI_KEDIP_MS (dipanggil tiap loop, non-blocking).
void perbaruiLed() {
  if (ledMenyala && (millis() - waktuLedMenyala >= DURASI_KEDIP_MS)) {
    digitalWrite(PIN_LED, LOW);
    ledMenyala = false;
  }
}

// Kirim satu tombol keyboard (tekan lalu lepas).
void kirimTombolKeyboard(uint8_t kodeTombol, const char* namaTombol) {
  LaporanKeyboard laporan = {0, 0, {0, 0, 0, 0, 0, 0}};
  laporan.tombol[0] = kodeTombol;
  laporanInputKeyboard.setValue((uint8_t*)&laporan, sizeof(laporan));
  laporanInputKeyboard.notify();
  delay(JEDA_TEKAN_LEPAS_MS);
  memset(&laporan, 0, sizeof(laporan));
  laporanInputKeyboard.setValue((uint8_t*)&laporan, sizeof(laporan));
  laporanInputKeyboard.notify();
  Serial.print("Gesture -> tombol ");
  Serial.println(namaTombol);
  kedipLed();
}

// Kirim satu tombol media (volume naik/turun, tekan lalu lepas).
void kirimTombolMedia(uint8_t bitTombol, const char* namaTombol) {
  LaporanConsumer laporan = {bitTombol};
  laporanInputConsumer.setValue((uint8_t*)&laporan, sizeof(laporan));
  laporanInputConsumer.notify();
  delay(JEDA_TEKAN_LEPAS_MS);
  laporan.tombol = 0;
  laporanInputConsumer.setValue((uint8_t*)&laporan, sizeof(laporan));
  laporanInputConsumer.notify();
  Serial.print("Gesture -> tombol ");
  Serial.println(namaTombol);
  kedipLed();
}

// Terjemahkan satu gesture APDS9960 menjadi tombol keyboard.
// Mengembalikan true bila ada tombol yang dikirim.
bool prosesGesture(int gesture) {
  switch (gesture) {
    case DIR_RIGHT:
      kirimTombolKeyboard(HID_PAGE_DOWN, "PageDown (slide berikut)");
      return true;
    case DIR_LEFT:
      kirimTombolKeyboard(HID_PAGE_UP, "PageUp (slide sebelum)");
      return true;
    case DIR_UP:
      kirimTombolMedia(CONSUMER_VOLUME_UP, "Volume Up");
      return true;
    case DIR_DOWN:
      kirimTombolMedia(CONSUMER_VOLUME_DOWN, "Volume Down");
      return true;
    case DIR_NEAR:
      kirimTombolKeyboard(HID_F5, "F5 (mulai presentasi)");
      return true;
    case DIR_FAR:
      kirimTombolKeyboard(HID_ESC, "Esc (akhiri presentasi)");
      return true;
    default:
      return false;
  }
}

// Siapkan Bluetooth sebagai keyboard HID (advertising + bonding).
void mulaiKeyboardBle() {
  BTStatus status = BLE.begin(NAMA_BLE);
  if (!status) {
    Serial.print("GAGAL: BLE tidak bisa mulai: ");
    Serial.println(status.toString());
    while (true) {
      delay(1000);
    }
  }

  BLESecurity keamanan = BLE.getSecurity();
  keamanan.setAuthenticationMode(true, false, true);

  BLEServer server = BLE.createServer();
  server.onConnect([](BLEServer s, const BLEConnInfo& conn) {
    Serial.print("Laptop terhubung: ");
    Serial.println(conn.getAddress().toString().c_str());
    perangkatTerhubung = true;
  });
  server.onDisconnect([](BLEServer s, const BLEConnInfo& conn, uint8_t reason) {
    Serial.print("Laptop terputus (alasan 0x");
    Serial.print(reason, HEX);
    Serial.println("), advertising lagi.");
    perangkatTerhubung = false;
    BLE.startAdvertising();
  });

  BLEHIDDevice hid(server);
  hid.manufacturer("Espressif");
  hid.pnp(0x02, 0x05AC, 0x820A, 0x0210);
  hid.hidInfo(0x00, 0x01);
  hid.reportMap(DESKRIPTOR_HID, sizeof(DESKRIPTOR_HID));

  laporanInputKeyboard = hid.inputReport(REPORT_ID_KEYBOARD);
  laporanInputConsumer = hid.inputReport(REPORT_ID_CONSUMER);
  server.start();

  BLEAdvertising iklan = BLE.getAdvertising();
  iklan.setAppearance(BLE_APPEARANCE_HID_KEYBOARD);
  iklan.setScanResponse(true);
  iklan.start();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);

  Wire.begin(PIN_SDA, PIN_SCL);

  // Sensor gesture: inisialisasi lalu aktifkan mode gesture.
  if (!sensorGesture.init()) {
    Serial.println("GAGAL: APDS9960 tidak terdeteksi, cek wiring I2C!");
    while (true) {
      delay(1000);
    }
  }
  if (!sensorGesture.enableGestureSensor(true)) {
    Serial.println("GAGAL: mode gesture APDS9960 tidak bisa diaktifkan!");
    while (true) {
      delay(1000);
    }
  }

  // Keyboard Bluetooth: mulai advertising sebagai "Remote Presentasi ESP32".
  mulaiKeyboardBle();
  Serial.println("Remote presentasi siap. Pairing Bluetooth dari laptop, lalu gerakkan tangan di atas sensor.");
}

void loop() {
  perbaruiLed();

  if (millis() - waktuBacaTerakhir < INTERVAL_BACA_MS) {
    return;
  }
  waktuBacaTerakhir = millis();

  // Belum terhubung ke laptop = tidak ada yang menerima tombol, lewati.
  if (!perangkatTerhubung) {
    return;
  }

  // Jeda antar gesture supaya satu gerakan tidak terkirim dua kali.
  if (millis() - waktuGestureTerakhir < JEDA_ANTAR_GESTURE_MS) {
    return;
  }

  if (!sensorGesture.isGestureAvailable()) {
    return;
  }

  int gesture = sensorGesture.readGesture();
  if (prosesGesture(gesture)) {
    waktuGestureTerakhir = millis();
  }
}
