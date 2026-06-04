#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include "DHT.h"

#define DHTPIN 23     // Pin data DHT11
#define DHTTYPE DHT11 // Tipe sensor DHT
#define LDRPIN 34     // Pin Analog LDR (ADC1)

// ==========================================
// Class untuk Mengelola Sensor DHT11
// ==========================================
class SensorDHT
{
private:
  DHT dht;
  float suhu;
  float kelembapan;

public:
  SensorDHT(uint8_t pin, uint8_t type) : dht(pin, type)
  {
    suhu = 0.0;
    kelembapan = 0.0;
  }

  void mulai()
  {
    dht.begin();
  }

  void perbaruiData()
  {
    kelembapan = dht.readHumidity();
    suhu = dht.readTemperature();
  }

  float getSuhu() { return suhu; }
  float getKelembapan() { return kelembapan; }

  bool apakahError()
  {
    return (isnan(kelembapan) || isnan(suhu));
  }
};

// ==========================================
// Class untuk Mengelola Modul LDR
// ==========================================
class SensorLDR
{
private:
  uint8_t pinAnalis;
  int nilaiCahaya;

public:
  SensorLDR(uint8_t pin)
  {
    pinAnalis = pin;
    nilaiCahaya = 0;
  }

  void mulai()
  {
    pinMode(pinAnalis, INPUT);
  }

  void perbaruiData()
  {
    int nilaiAsli = analogRead(pinAnalis);
    nilaiCahaya = 4095 - nilaiAsli;
  }

  int getNilaiCahaya()
  {
    return nilaiCahaya;
  }
};

// Instansiasi Objek Global
SensorDHT dhtSensor(DHTPIN, DHTTYPE);
SensorLDR ldrSensor(LDRPIN);
WiFiManager wifiManager;

void setup()
{
  Serial.begin(115200);
  Serial.println("=================================");
  Serial.println("Sistem Monitoring: DHT11 & LDR   ");
  Serial.println("=================================");

  // ==========================================
  // Konfigurasi WiFi dengan WiFiManager
  // ==========================================
  Serial.println("\n>> Memulai koneksi WiFi...");
  
  // Uncomment baris di bawah untuk mereset pengaturan WiFi (untuk testing)
  // wifiManager.resetSettings();
  
  // Membuat hotspot dengan nama "ESP32-Monitor"
  // Jika tidak bisa connect, akan membuat AP dengan nama ini
  // Password default: "password123" (bisa diubah atau dihapus)
  wifiManager.setConfigPortalTimeout(180); // Timeout 3 menit
  
  if (!wifiManager.autoConnect("ESP32-Monitor", "password123"))
  {
    Serial.println(">> Gagal terkoneksi dan timeout tercapai");
    delay(3000);
    ESP.restart(); // Reset dan coba lagi
  }

  // Jika sampai di sini, berarti sudah terhubung ke WiFi
  Serial.println("\n>> WiFi Terhubung!");
  Serial.print(">> IP Address: ");
  Serial.println(WiFi.localIP());
  Serial.print(">> SSID: ");
  Serial.println(WiFi.SSID());
  Serial.println("=================================\n");

  // Memulai kedua sensor
  dhtSensor.mulai();
  ldrSensor.mulai();
}

void loop()
{
  // Jeda 2 detik (mengikuti kecepatan baca DHT11)
  delay(2000);

  // Perbarui data dari kedua sensor
  dhtSensor.perbaruiData();
  ldrSensor.perbaruiData();

  // Tampilkan data DHT11 (jika tidak error)
  Serial.print("Data Sensor -> ");
  if (dhtSensor.apakahError())
  {
    Serial.print("DHT11: [ERROR] | ");
  }
  else
  {
    Serial.print("Suhu: ");
    Serial.print(dhtSensor.getSuhu());
    Serial.print(" °C, Kelembapan: ");
    Serial.print(dhtSensor.getKelembapan());
    Serial.print(" % | ");
  }

  // Tampilkan data LDR
  Serial.print("Intensitas Cahaya (LDR): ");
  Serial.println(ldrSensor.getNilaiCahaya());
}