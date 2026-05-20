// ESP32 #2 - Sensor de corrente na rede segregada (ESP-NOW)
// SCT-013-030 no GPIO 34 com circuito de bias em 1.65V

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

// === CONFIGURAR ===
uint8_t peerMAC[] = {0xB0, 0xA7, 0x32, 0x29, 0xA2, 0x30}; // MAC da ESP32 gateway
int wifiChannel = 2; // mesmo canal WiFi da ESP32 #1
#define SENSOR_PIN 34
#define DEVICE_ID "robo_01"
#define TENSAO_REDE 220.0   // tensão da rede (V)
#define SCT_RATIO 30.0      // SCT-013-030 = 30A/1V
#define R_CARGA 33.0        // resistor de carga (ohms)
#define ADC_VREF 3.3
#define ADC_MAX 4095.0
#define AMOSTRAS 1000       // amostras por ciclo de medição
// =================

float medirCorrenteRMS() {
  long soma = 0;
  int offset = 2048; // 1.65V = ~2048

  for (int i = 0; i < AMOSTRAS; i++) {
    int leitura = analogRead(SENSOR_PIN) - offset;
    soma += (long)leitura * leitura;
    delayMicroseconds(100);
  }

  float rms_adc = sqrt((float)soma / AMOSTRAS);
  if (rms_adc < 5) return 0; // sem sensor / sem carga
  float vrms = (rms_adc * ADC_VREF) / ADC_MAX;
  float irms = (vrms / R_CARGA) * SCT_RATIO;
  return irms;
}

void onSend(const uint8_t *mac, esp_now_send_status_t status) {
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "OK" : "FALHOU");
}

void setup() {
  Serial.begin(115200);
  analogSetAttenuation(ADC_11db);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  esp_wifi_set_channel(wifiChannel, WIFI_SECOND_CHAN_NONE);

  uint8_t mac[6];
  esp_wifi_get_mac(WIFI_IF_STA, mac);
  Serial.printf("MAC: %02X:%02X:%02X:%02X:%02X:%02X\n",
    mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  Serial.print("MAC: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("Erro ESP-NOW");
    return;
  }
  esp_now_register_send_cb(onSend);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, peerMAC, 6);
  peer.channel = wifiChannel;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
}

void loop() {
  float corrente = medirCorrenteRMS();
  float potencia = corrente * TENSAO_REDE;
  
  // Proteger contra NaN
  if (isnan(corrente) || isinf(corrente)) corrente = 0;
  if (isnan(potencia) || isinf(potencia)) potencia = 0;
  
  const char* status = corrente < 0.1 ? "desligado" : "ligado";

  char msg[150];
  snprintf(msg, sizeof(msg),
    "{\"device\":\"%s\",\"corrente\":%.2f,\"potencia\":%.1f,\"status\":\"%s\"}",
    DEVICE_ID, corrente, potencia, status);

  esp_now_send(peerMAC, (uint8_t*)msg, strlen(msg));
  Serial.println(msg);

  delay(5000);
}
