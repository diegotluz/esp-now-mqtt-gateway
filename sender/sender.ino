#include <SPI.h>
#include <LoRa.h>

#define SS 18
#define RST 14
#define DIO0 26
#define FREQ 915E6  // 915MHz para Brasil (AU915)

int counter = 0;

void setup() {
  Serial.begin(115200);
  LoRa.setPins(SS, RST, DIO0);

  if (!LoRa.begin(FREQ)) {
    Serial.println("Falha ao iniciar LoRa!");
    while (1);
  }
  Serial.println("LoRa Sender pronto");
}

void loop() {
  LoRa.beginPacket();
  LoRa.print("Hello ");
  LoRa.print(counter);
  LoRa.endPacket();

  Serial.print("Enviado: Hello ");
  Serial.println(counter);
  counter++;
  delay(2000);
}
