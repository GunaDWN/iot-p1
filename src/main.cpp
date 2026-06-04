#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "DHT.h"

#define DHTPIN 23     // Pin data DHT11
#define DHTTYPE DHT11 // Tipe sensor DHT
#define LDRPIN 34     // Pin Analog LDR (ADC1)

// ==========================================
// Konfigurasi MQTT Broker (Mosquitto)
// ==========================================
const char* mqtt_server = "192.168.1.81";       // Ganti dengan IP Ubuntu Anda
const int mqtt_port = 1883;
const char* mqtt_client_id = "ESP32-Monitor";    // ID unik untuk client
// Jika Mosquitto pakai username/password, uncomment dan isi:
// const char* mqtt_user = "username";
// const char* mqtt_pass = "password";

// MQTT Topics
const char* topic_data = "esp32/sensor/data";  // 1 topic untuk semua data
const char* topic_status = "esp32/status";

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
WiFiClient espClient;
PubSubClient mqttClient(espClient);

// ==========================================
// Non-Blocking Delay Variables
// ==========================================
unsigned long waktuSebelumnya = 0;
const unsigned long intervalBaca = 2000;  // Interval 2 detik

// ==========================================
// Fungsi untuk koneksi ke MQTT Broker
// ==========================================
void connectMQTT()
{
  while (!mqttClient.connected())
  {
    Serial.print(">> Mencoba koneksi ke MQTT Broker...");
    
    // Jika pakai username/password, uncomment baris ini:
    // if (mqttClient.connect(mqtt_client_id, mqtt_user, mqtt_pass))
    
    // Tanpa username/password:
    if (mqttClient.connect(mqtt_client_id))
    {
      Serial.println(" Terhubung!");
      // Publish status online
      mqttClient.publish(topic_status, "online");
    }
    else
    {
      Serial.print(" Gagal, rc=");
      Serial.print(mqttClient.state());
      Serial.println(" Coba lagi dalam 5 detik...");
      delay(5000);
    }
  }
}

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

  // ==========================================
  // Konfigurasi MQTT
  // ==========================================
  Serial.println("\n>> Menghubungkan ke MQTT Broker...");
  mqttClient.setServer(mqtt_server, mqtt_port);
  connectMQTT();
  
  Serial.println("=================================\n");
}

void loop()
{
  // Pastikan MQTT tetap terhubung (non-blocking)
  if (!mqttClient.connected())
  {
    connectMQTT();
  }
  mqttClient.loop();  // Selalu dipanggil untuk handle MQTT

  // Non-Blocking Delay dengan millis()
  unsigned long waktuSekarang = millis();
  
  if (waktuSekarang - waktuSebelumnya >= intervalBaca)
  {
    waktuSebelumnya = waktuSekarang;  // Update waktu terakhir

    // Perbarui data dari kedua sensor
    dhtSensor.perbaruiData();
    ldrSensor.perbaruiData();

    // Buat JSON document
    JsonDocument doc;
    
    // Ambil data sensor
    int nilaiCahaya = ldrSensor.getNilaiCahaya();
    
    // Tampilkan data di Serial
    Serial.print("Data Sensor -> ");
    
    if (dhtSensor.apakahError())
    {
      Serial.print("DHT11: [ERROR] | ");
      doc["error"] = "DHT11 Error";
    }
    else
    {
      float suhu = dhtSensor.getSuhu();
      float kelembapan = dhtSensor.getKelembapan();
      
      Serial.print("Suhu: ");
      Serial.print(suhu);
      Serial.print(" °C, Kelembapan: ");
      Serial.print(kelembapan);
      Serial.print(" % | ");
      
      // Masukkan data ke JSON
      doc["suhu"] = suhu;
      doc["kelembapan"] = kelembapan;
    }
    
    Serial.print("Intensitas Cahaya (LDR): ");
    Serial.println(nilaiCahaya);
    
    // Tambahkan data cahaya dan timestamp
    doc["cahaya"] = nilaiCahaya;
    doc["timestamp"] = millis();
    doc["device"] = "ESP32-Monitor";
    
    // Serialize JSON ke string
    char jsonBuffer[256];
    serializeJson(doc, jsonBuffer);
    
    // Publish semua data dalam 1 topic
    mqttClient.publish(topic_data, jsonBuffer);
    
    Serial.print(">> Data JSON dipublish: ");
    Serial.println(jsonBuffer);
  }
  
  // Loop akan terus berjalan tanpa blocking
  // MQTT tetap responsif untuk menerima/mengirim message
}