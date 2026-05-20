// ESP32 #1 - Gateway: ESP-NOW → MQTT (com buffer offline)
// Recebe dados via ESP-NOW e publica no broker MQTT para o Zabbix

#include <WiFi.h>
#include <esp_now.h>
#include <PubSubClient.h>
#include <Preferences.h>

// === CONFIGURAR ===
const char* WIFI_SSID = "SEU_SSID";
const char* WIFI_PASS = "SUA_SENHA";
const char* MQTT_SERVER = "IP_DO_BROKER";
const int MQTT_PORT = 1883;
const char* MQTT_TOPIC = "zabbix/sensores";
const char* MQTT_USER = "";  // deixe vazio se não usar auth
const char* MQTT_PASS = "";
uint8_t peerMAC[] = {0xB0, 0xA7, 0x32, 0x28, 0x1A, 0x80}; // MAC da ESP32 sensor
// =================

#define BUFFER_MAX 200

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
Preferences prefs;

// Buffer circular em NVS (sobrevive a reboot)
int bufferHead = 0;
int bufferTail = 0;
int bufferCount = 0;

void bufferSave(const char* msg) {
  if (bufferCount >= BUFFER_MAX) return; // buffer cheio, descarta
  char key[8];
  snprintf(key, sizeof(key), "b%d", bufferHead);
  prefs.putString(key, msg);
  bufferHead = (bufferHead + 1) % BUFFER_MAX;
  bufferCount++;
  prefs.putInt("head", bufferHead);
  prefs.putInt("count", bufferCount);
}

bool bufferFlush() {
  while (bufferCount > 0 && mqtt.connected()) {
    char key[8];
    snprintf(key, sizeof(key), "b%d", bufferTail);
    String msg = prefs.getString(key, "");
    if (msg.length() > 0) {
      if (!mqtt.publish(MQTT_TOPIC, msg.c_str())) return false;
      Serial.print("Buffer enviado: ");
      Serial.println(msg);
    }
    bufferTail = (bufferTail + 1) % BUFFER_MAX;
    bufferCount--;
    prefs.putInt("tail", bufferTail);
    prefs.putInt("count", bufferCount);
  }
  return true;
}

void publishOrBuffer(const char* msg) {
  if (mqtt.connected()) {
    if (!mqtt.publish(MQTT_TOPIC, msg)) {
      bufferSave(msg);
    }
  } else {
    bufferSave(msg);
    Serial.print("Offline - bufferizado (");
    Serial.print(bufferCount);
    Serial.println(" msgs)");
  }
}

void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  char msg[len + 1];
  memcpy(msg, data, len);
  msg[len] = '\0';
  Serial.print("ESP-NOW rx: ");
  Serial.println(msg);
  publishOrBuffer(msg);
}

void mqttReconnect() {
  if (mqtt.connected()) return;
  Serial.print("MQTT conectando...");
  String clientId = "esp32gw-" + String(random(0xffff), HEX);
  if (mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASS)) {
    Serial.println("OK");
    bufferFlush();
  } else {
    Serial.print("falhou rc=");
    Serial.println(mqtt.state());
  }
}

void setup() {
  Serial.begin(115200);

  // Recuperar estado do buffer
  prefs.begin("buffer", false);
  bufferHead = prefs.getInt("head", 0);
  bufferTail = prefs.getInt("tail", 0);
  bufferCount = prefs.getInt("count", 0);
  Serial.printf("Buffer: %d msgs pendentes\n", bufferCount);

  // WiFi
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.printf("\nWiFi OK - IP: %s | Canal: %d\n",
    WiFi.localIP().toString().c_str(), WiFi.channel());

  // MQTT
  mqtt.setServer(MQTT_SERVER, MQTT_PORT);

  // ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("Erro ESP-NOW");
    return;
  }
  esp_now_register_recv_cb(onRecv);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, peerMAC, 6);
  peer.channel = WiFi.channel();
  peer.encrypt = false;
  esp_now_add_peer(&peer);

  Serial.print("MAC: ");
  Serial.println(WiFi.macAddress());
}

unsigned long lastReconnect = 0;

void loop() {
  // Reconectar WiFi se caiu
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.reconnect();
    delay(1000);
    return;
  }

  // Reconectar MQTT a cada 5s se desconectado
  if (!mqtt.connected() && millis() - lastReconnect > 5000) {
    lastReconnect = millis();
    mqttReconnect();
  }

  mqtt.loop();
}
