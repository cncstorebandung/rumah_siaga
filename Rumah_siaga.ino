#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ==================== DEFINISI PIN ====================
#define PIN_API     26 // IR Flame Sensor (DO)
#define PIN_GETAR   27 // SW-420 Vibration Sensor (DO)
#define WATER_PIN   32 // Water Level Sensor (S - Analog)

#define LED_API     25 // Merah
#define LED_GETAR   13 // Kuning
#define LED_AIR     12 // Biru
#define BUZZER_PIN  14

// ==================== KALIBRASI LOGIKA ====================
// Ubah true/false kalau ternyata modulmu kebalik
const bool API_BAHAYA_KETIKA_LOW   = true;  // Flame IR: umumnya LOW saat ada api
const bool GETAR_BAHAYA_KETIKA_LOW = false; // SW-420: umumnya HIGH saat ada getaran (LOW saat diam)

// Batas Water Level (ADC 12-bit)
#define BATAS_WASPADA 100
#define BATAS_BANJIR  1000

// Debounce / hold (ms) agar glitch sesaat tidak bikin bunyi terus
const unsigned long HOLD_API_MS   = 150;
const unsigned long HOLD_GETAR_MS = 250;

// ==================== WAKTU NON-BLOCKING ====================
unsigned long lastReadMs   = 0;
unsigned long lastOledMs   = 0;
unsigned long lastBuzzerMs = 0;
bool buzzerState           = false;

const unsigned long intervalBaca   = 50;  // ms
const unsigned long intervalOled   = 200; // ms
const unsigned long intervalBuzzer = 150; // ms

// Timer hold status bahaya
unsigned long apiLastTrigMs   = 0;
unsigned long getarLastTrigMs = 0;

// Status terbaru
bool apiBahaya   = false;
bool getarBahaya = false;
bool airBahaya   = false;
int nilaiAir     = 0;
int teganganMv   = 0;
const char* labelAir = "AMAN";

void setup() {
  Serial.begin(115200);

  pinMode(PIN_API, INPUT_PULLUP);
  pinMode(PIN_GETAR, INPUT); // SW-420 umumnya punya komparator push-pull; ganti INPUT_PULLUP jika open-drain
  pinMode(WATER_PIN, INPUT);
  analogReadResolution(12);

  pinMode(LED_API, OUTPUT);
  pinMode(LED_GETAR, OUTPUT);
  pinMode(LED_AIR, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  digitalWrite(LED_API, LOW);
  digitalWrite(LED_GETAR, LOW);
  digitalWrite(LED_AIR, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED tidak terdeteksi! Cek SDA/SCL atau alamat 0x3C/0x3D.");
    for (;;);
  }

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 12);
  display.println("RUMAH SIAGA BENCANA");
  display.println("Logic fixed & siap!");
  display.display();
}

void loop() {
  unsigned long now = millis();

  // 1. Baca semua sensor secara berkala
  if (now - lastReadMs >= intervalBaca) {
    lastReadMs = now;

    int rawApi   = digitalRead(PIN_API);
    int rawGetar = digitalRead(PIN_GETAR);
    nilaiAir     = analogRead(WATER_PIN);
    teganganMv   = analogReadMilliVolts(WATER_PIN);

    bool apiRawBahaya   = API_BAHAYA_KETIKA_LOW   ? (rawApi == LOW)   : (rawApi == HIGH);
    bool getarRawBahaya = GETAR_BAHAYA_KETIKA_LOW ? (rawGetar == LOW) : (rawGetar == HIGH);

    if (apiRawBahaya)   apiLastTrigMs   = now;
    if (getarRawBahaya) getarLastTrigMs = now;

    apiBahaya   = (apiLastTrigMs   != 0) && (now - apiLastTrigMs   <= HOLD_API_MS);
    getarBahaya = (getarLastTrigMs != 0) && (now - getarLastTrigMs <= HOLD_GETAR_MS);

    if (nilaiAir < BATAS_WASPADA) {
      labelAir  = "AMAN";
      airBahaya = false;
    } else if (nilaiAir < BATAS_BANJIR) {
      labelAir  = "WSPD";
      airBahaya = true;
    } else {
      labelAir  = "BNJR";
      airBahaya = true;
    }

    // Tiap LED mewakili kondisi masing-masing
    digitalWrite(LED_API, apiBahaya ? HIGH : LOW);
    digitalWrite(LED_GETAR, getarBahaya ? HIGH : LOW);
    digitalWrite(LED_AIR, airBahaya ? HIGH : LOW);

    Serial.print("RAW[API:");
    Serial.print(rawApi);
    Serial.print(",GTR:");
    Serial.print(rawGetar);
    Serial.print("] | API:");
    Serial.print(apiBahaya ? "BAHAYA" : "AMAN");
    Serial.print(" | GTR:");
    Serial.print(getarBahaya ? "BAHAYA" : "AMAN");
    Serial.print(" | AIR:");
    Serial.print(labelAir);
    Serial.print(" (ADC:");
    Serial.print(nilaiAir);
    Serial.print(", ");
    Serial.print(teganganMv);
    Serial.println("mV)");
  }

  // 2. Buzzer tetap bunyi selama ada minimal 1 sensor bahaya
  bool adaBahaya = apiBahaya || getarBahaya || airBahaya;
  if (adaBahaya) {
    if (now - lastBuzzerMs >= intervalBuzzer) {
      lastBuzzerMs = now;
      buzzerState = !buzzerState;
      digitalWrite(BUZZER_PIN, buzzerState ? HIGH : LOW);
    }
  } else {
    buzzerState = false;
    digitalWrite(BUZZER_PIN, LOW);
  }

  // 3. Tampilan singkat di OLED
  if (now - lastOledMs >= intervalOled) {
    lastOledMs = now;

    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println(adaBahaya ? "STATUS: BAHAYA!" : "STATUS: AMAN");
    display.println("----------------");

    display.setCursor(0, 18);
    display.print("API : ");
    display.println(apiBahaya ? "BAHAYA" : "AMAN");

    display.setCursor(0, 30);
    display.print("GTR : ");
    display.println(getarBahaya ? "BAHAYA" : "AMAN");

    display.setCursor(0, 42);
    display.print("AIR : ");
    display.print(labelAir);
    display.print(" (");
    display.print(nilaiAir);
    display.println(")");

    display.setCursor(0, 54);
    display.print("Volt: ");
    display.print(teganganMv);
    display.println(" mV");

    display.display();
  }
}