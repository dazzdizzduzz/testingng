#include <Arduino.h>
#include <DHT.h>

// ========== DHT11 PIN CONFIGURATION ==========
#define DHTPIN 4        // GPIO4 untuk DHT11 data pin
#define DHTTYPE DHT11   // Tipe sensor DHT11

// ========== SOIL MOISTURE SENSOR CONFIGURATION ==========
#define SOIL_MOISTURE_PIN 32   // GPIO32 (ADC pin yang valid) untuk Analog Input soil moisture
#define ADC_MAX 4095          // Resolusi 12-bit ADC pada ESP32
#define ANALOG_READ_SAMPLES 5 // Jumlah sampling untuk rata-rata

// ========== RELAY PIN CONFIGURATION ==========
#define RELAY_PIN 19          // GPIO19 untuk relay control

// ========== CALIBRATION VALUES (Sesuaikan berdasarkan pengujian) ==========
#define SOIL_DRY_VALUE 3700   // Nilai ADC ketika tanah kering (udara)
#define SOIL_WET_VALUE 1200   // Nilai ADC ketika tanah basah (air)

// ========== RELAY CONTROL THRESHOLDS ==========
#define PUMP_ON_THRESHOLD 35    // Pompa menyala ketika kelembapan < 35%
#define PUMP_OFF_THRESHOLD 65   // Pompa mati ketika kelembapan > 65%

// Inisialisasi DHT
DHT dht(DHTPIN, DHTTYPE);

// Counter untuk tracking
int readCount = 0;
int errorCount = 0;
bool pumpActive = false;
bool autoMode = true;  // true = otomatis, false = manual
String inputBuffer = "";

// Fungsi untuk memproses command dari Serial
void processSerialCommand(String command) {
  command.toUpperCase();
  command.trim();
  
  // DEBUG: Tampilkan command yang diterima
  Serial.print("\n[DEBUG] Command diterima: '");
  Serial.print(command);
  Serial.println("'");
  
  if (command == "ON") {
    digitalWrite(RELAY_PIN, HIGH);
    pumpActive = true;
    autoMode = false;  // Switch ke manual mode
    Serial.println("✅ Perintah diterima: Pompa DINYALAKAN (MANUAL)");
    Serial.println("   Mode: MANUAL CONTROL");
  }
  else if (command == "OFF") {
    digitalWrite(RELAY_PIN, LOW);
    pumpActive = false;
    autoMode = false;  // Switch ke manual mode
    Serial.println("✅ Perintah diterima: Pompa DIMATIKAN (MANUAL)");
    Serial.println("   Mode: MANUAL CONTROL");
  }
  else if (command == "AUTO") {
    autoMode = true;
    Serial.println("✅ Beralih ke mode OTOMATIS");
    Serial.println("   Pompa akan dikontrol berdasarkan kelembapan tanah\n");
  }
  else if (command == "STATUS") {
    Serial.println("\n╔════════════════════════════════════════╗");
    Serial.println("║           STATUS SISTEM              ║");
    Serial.println("╚════════════════════════════════════════╝");
    Serial.print("Mode: ");
    Serial.println(autoMode ? "🤖 OTOMATIS" : "🖱️  MANUAL");
    Serial.print("Pompa: ");
    Serial.println(pumpActive ? "⚡ MENYALA" : "⏹️  MATI");
    Serial.println("════════════════════════════════════════\n");
  }
  else if (command == "HELP") {
    Serial.println("\n╔════════════════════════════════════════╗");
    Serial.println("║      PERINTAH KONTROL POMPA          ║");
    Serial.println("╚════════════════════════════════════════╝");
    Serial.println("Ketik perintah di Serial Monitor:");
    Serial.println("  📌 ON      - Hidupkan pompa (MANUAL)");
    Serial.println("  📌 OFF     - Matikan pompa (MANUAL)");
    Serial.println("  📌 AUTO    - Kembali ke mode OTOMATIS");
    Serial.println("  📌 STATUS  - Lihat status sistem");
    Serial.println("  📌 HELP    - Tampilkan bantuan ini");
    Serial.println("════════════════════════════════════════\n");
  }
  else if (command.length() > 0) {
    Serial.println("❌ Perintah tidak dikenali: \"" + command + "\"");
    Serial.println("   Ketik 'HELP' untuk melihat daftar perintah\n");
  }
}

// Fungsi untuk membaca sensor soil moisture dengan averaging
int readSoilMoisture() {
  int total = 0;
  for (int i = 0; i < ANALOG_READ_SAMPLES; i++) {
    total += analogRead(SOIL_MOISTURE_PIN);
    delay(50);
  }
  return total / ANALOG_READ_SAMPLES;
}

// Fungsi untuk convert nilai ADC ke persentase (0-100%)
float convertToPercentage(int rawValue) {
  // Formula: (DRY - RAW) / (DRY - WET) * 100%
  // Jika tanah kering: nilai = 3700, hasil 0%
  // Jika tanah basah: nilai = 1200, hasil 100%
  
  float percentage = ((float)(SOIL_DRY_VALUE - rawValue) / (SOIL_DRY_VALUE - SOIL_WET_VALUE)) * 100.0;
  
  // Limit nilai ke 0-100%
  if (percentage < 0) percentage = 0;
  if (percentage > 100) percentage = 100;
  
  return percentage;
}

// Fungsi untuk menentukan status kelembapan tanah
String getSoilStatus(float soilMoisture) {
  if (soilMoisture < 30) {
    return "🔴 KERING (Perlu disiram)";
  } else if (soilMoisture < 60) {
    return "🟡 NORMAL (Kondisi baik)";
  } else {
    return "🔵 BASAH (Kemungkinan overwatering)";
  }
}

// Fungsi untuk kontrol relay pompa otomatis
void controlPump(float soilMoisture) {
  // Hanya kontrol otomatis jika mode AUTO
  if (!autoMode) {
    // DEBUG: Mode manual
    if (pumpActive) {
      Serial.println("     ⚡ RELAY: Pompa SEDANG MENYALA (MANUAL)");
    }
    else {
      Serial.println("     ⏹️  RELAY: Pompa MATI (MANUAL)");
    }
    return;  // Manual mode, tidak perlu otomatis
  }
  
  // Hysteresis control untuk mencegah relay nyala-mati terus
  if (soilMoisture < PUMP_ON_THRESHOLD && !pumpActive) {
    // Tanah terlalu kering, aktifkan pompa
    digitalWrite(RELAY_PIN, HIGH);
    pumpActive = true;
    Serial.println("     🔴 RELAY: Pompa DINYALAKAN (AUTO - KERING)");
  } 
  else if (soilMoisture > PUMP_OFF_THRESHOLD && pumpActive) {
    // Tanah sudah cukup basah, matikan pompa
    digitalWrite(RELAY_PIN, LOW);
    pumpActive = false;
    Serial.println("     🟢 RELAY: Pompa DIMATIKAN (AUTO - BASAH)");
  }
  else if (pumpActive) {
    Serial.println("     ⚡ RELAY: Pompa SEDANG MENYALA (AUTO)");
  }
  else {
    Serial.println("     ⏹️  RELAY: Pompa MATI (AUTO - STANDBY)");
  }
}

void setup() {
  // Inisialisasi Serial Communication (115200 baud)
  Serial.begin(115200);
  delay(1000);
  
  // Setup Relay Pin sebagai OUTPUT
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);  // Default: Pompa MATI
  
  // Setup Analog Pin untuk soil moisture (tidak perlu pinMode untuk input analog)
  analogReadResolution(12);  // Set ADC resolution ke 12-bit (0-4095)
  
  Serial.println("\n\n╔════════════════════════════════════════════════════════╗");
  Serial.println("║  ESP-32 + DHT11 + SOIL MOISTURE + RELAY PUMP TEST   ║");
  Serial.println("╚════════════════════════════════════════════════════════╝\n");
  
  Serial.println("📋 INFORMASI KONFIGURASI:");
  Serial.println("   ✓ DHT11 Data Pin: GPIO4 (D4)");
  Serial.println("   ✓ Soil Moisture Pin: GPIO32 (ADC)");
  Serial.println("   ✓ Relay Control Pin: GPIO19 (D19)");
  Serial.println("   ✓ Tipe Sensor: DHT11 + Capacitive Soil Moisture");
  Serial.println("   ✓ Relay: 1 Channel 5V (Pompa Air Mini)");
  Serial.println("   ✓ Baud Rate: 115200");
  Serial.println("   ✓ Tegangan: 3.3V\n");
  
  Serial.println("🔧 KALIBRASI NILAI SENSOR:");
  Serial.print("   • Nilai Tanah Kering (Udara): ");
  Serial.println(SOIL_DRY_VALUE);
  Serial.print("   • Nilai Tanah Basah (Air): ");
  Serial.println(SOIL_WET_VALUE);
  Serial.println();
  
  Serial.println("⚙️  PENGATURAN RELAY OTOMATIS:");
  Serial.print("   • Pompa MENYALA ketika kelembapan < ");
  Serial.print(PUMP_ON_THRESHOLD);
  Serial.println("%");
  Serial.print("   • Pompa MATI ketika kelembapan > ");
  Serial.print(PUMP_OFF_THRESHOLD);
  Serial.println("%\n");
  
  Serial.println("🔄 Menginisialisasi sensor...");
  delay(1000);
  
  // Mulai sensor DHT
  dht.begin();
  
  Serial.println("✅ Semua sensor dan relay berhasil diinisialisasi!\n");
  Serial.println("📊 MULAI PEMBACAAN DATA:");
  Serial.println("════════════════════════════════════════════════════════\n");
  
  // Tampilkan bantuan command di startup
  delay(2000);
  Serial.println("\n💡 TIPS: Ketik 'HELP' di Serial Monitor untuk kontrol pompa!\n");
}

void loop() {
  // ========== BACA PERINTAH DARI SERIAL ==========
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (inputBuffer.length() > 0) {
        processSerialCommand(inputBuffer);
        inputBuffer = "";
      }
    } else {
      inputBuffer += c;
    }
  }
  
  readCount++;
  
  // ========== BACA SENSOR DHT11 ==========
  float humidity = dht.readHumidity();
  float temperature = dht.readTemperature();
  float tempF = dht.readTemperature(true);
  
  // ========== BACA SENSOR SOIL MOISTURE ==========
  int soilRawValue = readSoilMoisture();
  float soilMoisturePercent = convertToPercentage(soilRawValue);
  String soilStatus = getSoilStatus(soilMoisturePercent);
  
  // Tampilkan nomor pembacaan
  Serial.print("[Pembacaan #");
  Serial.print(readCount);
  Serial.println("]");
  
  // ========== VALIDASI DHT11 ==========
  if (isnan(humidity) || isnan(temperature)) {
    errorCount++;
    Serial.println("  ❌ ERROR - DHT11 gagal membaca!");
    Serial.print("     ⚠️  Total Error: ");
    Serial.print(errorCount);
    Serial.println(" kali\n");
    
    delay(2000);
    return;
  }
  
  // ========== TAMPILKAN DATA DHT11 ==========
  Serial.println("  🌡️  SENSOR DHT11:");
  Serial.print("     ✓ Kelembaban Udara: ");
  Serial.print(humidity, 1);
  Serial.print("% | Suhu: ");
  Serial.print(temperature, 1);
  Serial.print("°C (");
  Serial.print(tempF, 1);
  Serial.println("°F)");
  
  // Validasi range nilai normal DHT11
  if (humidity < 20 || humidity > 95) {
    Serial.println("     ⚠️  Peringatan: Nilai kelembaban luar range normal!");
  }
  if (temperature < 0 || temperature > 50) {
    Serial.println("     ⚠️  Peringatan: Nilai suhu luar range normal!");
  }
  
  // ========== TAMPILKAN DATA SOIL MOISTURE ==========
  Serial.println("  🌱 SENSOR SOIL MOISTURE:");
  Serial.print("     ✓ Kelembapan Tanah: ");
  Serial.print(soilMoisturePercent, 1);
  Serial.print("% | Raw Value: ");
  Serial.println(soilRawValue);
  Serial.print("     ✓ Status: ");
  Serial.println(soilStatus);
  
  // ========== KONTROL RELAY POMPA ==========
  Serial.println("  💧 SISTEM KONTROL POMPA:");
  Serial.print("     Mode: ");
  Serial.println(autoMode ? "🤖 OTOMATIS" : "🖱️  MANUAL");
  controlPump(soilMoisturePercent);
  
  // ========== STATISTIK ==========
  Serial.print("  📈 Statistik - Pembacaan Sukses: ");
  Serial.print(readCount - errorCount);
  Serial.print(" | Error: ");
  Serial.print(errorCount);
  Serial.print(" | Akurasi: ");
  Serial.print(((float)(readCount - errorCount) / readCount) * 100, 1);
  Serial.println("%");
  
  Serial.println("════════════════════════════════════════════════════════\n");
  
  // Delay 2 detik sebelum pembacaan berikutnya
  delay(2000);
}
