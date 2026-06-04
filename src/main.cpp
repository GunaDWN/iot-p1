#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include "DHT.h"

#define DHTPIN 23     // Pin data DHT11
#define DHTTYPE DHT11 // Tipe sensor DHT
#define LDRPIN 34     // Pin Analog LDR (ADC1)
#define BUTTON_RESET 0 // Tombol BOOT di GPIO 0

// ==========================================
// Konfigurasi MQTT Broker (akan diisi dari WiFiManager)
// ==========================================
char mqtt_server[40] = "192.168.1.81";  // Default value
char mqtt_port[6] = "1883";              // Default port
const char* mqtt_client_id = "ESP32-Monitor";

// MQTT Topics
const char* topic_data = "esp32/sensor/data";
const char* topic_status = "esp32/status";

// Preferences untuk simpan konfigurasi
Preferences preferences;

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
// Fungsi untuk menyimpan konfigurasi MQTT
// ==========================================
void saveMQTTConfig()
{
  preferences.begin("mqtt-config", false);
  preferences.putString("server", mqtt_server);
  preferences.putString("port", mqtt_port);
  preferences.end();
  Serial.println(">> Konfigurasi MQTT disimpan!");
}

// ==========================================
// Fungsi untuk memuat konfigurasi MQTT
// ==========================================
void loadMQTTConfig()
{
  preferences.begin("mqtt-config", true);
  String savedServer = preferences.getString("server", "192.168.1.81");
  String savedPort = preferences.getString("port", "1883");
  preferences.end();
  
  savedServer.toCharArray(mqtt_server, 40);
  savedPort.toCharArray(mqtt_port, 6);
  
  Serial.println(">> Konfigurasi MQTT dimuat:");
  Serial.print("   Server: ");
  Serial.println(mqtt_server);
  Serial.print("   Port: ");
  Serial.println(mqtt_port);
}

// ==========================================
// Callback untuk menyimpan parameter WiFiManager
// ==========================================
void saveConfigCallback()
{
  Serial.println(">> Parameter baru diterima, menyimpan...");
  saveMQTTConfig();
}

// ==========================================
// Fungsi untuk koneksi ke MQTT Broker
// ==========================================
void connectMQTT()
{
  while (!mqttClient.connected())
  {
    Serial.print(">> Mencoba koneksi ke MQTT Broker (");
    Serial.print(mqtt_server);
    Serial.print(":");
    Serial.print(mqtt_port);
    Serial.print(")...");
    
    if (mqttClient.connect(mqtt_client_id))
    {
      Serial.println(" Terhubung!");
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
  // Cek tombol BOOT untuk reset konfigurasi
  // Tekan 4x dalam 5 detik untuk reset
  // ==========================================
  pinMode(BUTTON_RESET, INPUT_PULLUP);
  
  Serial.println("\n>> Tekan tombol BOOT 4x untuk reset konfigurasi...");
  
  int pressCount = 0;
  unsigned long startTime = millis();
  bool lastState = HIGH;
  bool currentState;
  
  while (millis() - startTime < 5000) // 5 detik window
  {
    currentState = digitalRead(BUTTON_RESET);
    
    // Deteksi falling edge (tombol ditekan)
    if (lastState == HIGH && currentState == LOW) {
      pressCount++;
      Serial.print(">> Press ");
      Serial.print(pressCount);
      Serial.println("/4");
      
      if (pressCount >= 4) {
        Serial.println("\n>> 4x PRESS TERDETEKSI!");
        Serial.println(">> Menghapus semua konfigurasi WiFi & MQTT...");
        
        // Reset WiFi settings
        wifiManager.resetSettings();
        
        // Reset MQTT config
        preferences.begin("mqtt-config", false);
        preferences.clear();
        preferences.end();
        
        Serial.println(">> ✓ Konfigurasi berhasil dihapus!");
        Serial.println(">> ESP32 akan restart dalam 2 detik...");
        delay(2000);
        ESP.restart();
      }
      
      delay(200); // Debounce delay
    }
    
    lastState = currentState;
    delay(10);
  }
  
  Serial.println(">> Melanjutkan boot normal...\n");

  // ==========================================
  // Muat konfigurasi MQTT yang tersimpan
  // ==========================================
  loadMQTTConfig();

  // ==========================================
  // Konfigurasi WiFi dengan WiFiManager
  // ==========================================
  Serial.println("\n>> Memulai koneksi WiFi...");
  
  // Uncomment baris di bawah untuk mereset pengaturan WiFi & MQTT (untuk testing)
  // wifiManager.resetSettings();
  // preferences.begin("mqtt-config", false);
  // preferences.clear();
  // preferences.end();
  
  // Buat custom parameter untuk MQTT
  WiFiManagerParameter custom_mqtt_server("server", "MQTT Server/IP", mqtt_server, 40);
  WiFiManagerParameter custom_mqtt_port("port", "MQTT Port", mqtt_port, 6);
  WiFiManagerParameter custom_text("<br/><small>Masukkan alamat MQTT Broker (contoh: 192.168.1.100)</small>");
  
  // Tambahkan parameter ke WiFiManager
  wifiManager.addParameter(&custom_text);
  wifiManager.addParameter(&custom_mqtt_server);
  wifiManager.addParameter(&custom_mqtt_port);
  
  // Set callback untuk menyimpan konfigurasi
  wifiManager.setSaveConfigCallback(saveConfigCallback);
  
  // Set timeout untuk config portal
  wifiManager.setConfigPortalTimeout(180); // Timeout 3 menit
  
  // Membuat hotspot dengan nama "ESP32-Monitor"
  if (!wifiManager.autoConnect("ESP32-Monitor", "password123"))
  {
    Serial.println(">> Gagal terkoneksi dan timeout tercapai");
    delay(3000);
    ESP.restart();
  }

  // Ambil nilai parameter yang diinput user
  strcpy(mqtt_server, custom_mqtt_server.getValue());
  strcpy(mqtt_port, custom_mqtt_port.getValue());
  
  // Simpan konfigurasi baru
  saveMQTTConfig();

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
  int port = atoi(mqtt_port);  // Convert string to int
  mqttClient.setServer(mqtt_server, port);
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
