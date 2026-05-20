# ESP32 ESP-NOW → MQTT Gateway

PoC de monitoramento industrial usando duas ESP32-WROOM-32 comunicando via ESP-NOW, com publicação MQTT para integração com Zabbix.

## Problema

Monitorar equipamentos de automação robótica que:
- Não possuem IP e não são gerenciáveis
- Estão em uma rede segregada (sem comunicação com a rede corporativa)
- Não permitem instalação de agentes ou alteração de firmware

## Solução

Monitoramento **passivo e externo** usando sensores de corrente não-invasivos (SCT-013), com comunicação via rádio ESP-NOW entre duas ESP32 — sem depender da rede de automação.

## Arquitetura

> 📐 [Baixar diagrama editável (.excalidraw)](docs/arquitetura.excalidraw) — abra em [excalidraw.com](https://excalidraw.com)

![Arquitetura](docs/arquitetura.svg)

```
                    REDE SEGREGADA                    │         REDE CORPORATIVA
                    (automação)                      │
                                                     │
[Equipamento Robótico]                               │
        │                                            │
        │ (cabo de energia)                          │
        │                                            │
   ┌────┴────┐                                       │
   │ SCT-013 │ ← sensor abraça o cabo (não corta)   │
   └────┬────┘                                       │
        │ sinal analógico                            │
        │                                            │
┌───────┴──────────┐         rádio 2.4GHz        ┌───┴──────────────────┐
│  ESP32 SENSOR    │ ─────── ESP-NOW ──────────► │  ESP32 GATEWAY       │
│  (espnow_only/)  │    (sem rede, ponto-a-ponto)│  (espnow_wifi/)      │
│                  │                              │                      │
│  • Lê corrente  │                              │  • Recebe ESP-NOW    │
│  • Calcula RMS  │                              │  • Conecta WiFi      │
│  • Envia JSON   │                              │  • Publica MQTT      │
│                  │                              │  • Buffer offline    │
└──────────────────┘                              └───────┬──────────────┘
                                                          │ WiFi
                                                          │
                                                  ┌───────┴───────┐
                                                  │  MQTT Broker   │
                                                  │  (Mosquitto)   │
                                                  └───────┬───────┘
                                                          │
                                                  ┌───────┴───────┐
                                                  │    Zabbix      │
                                                  └───────────────┘
```

## Estrutura do Projeto

```
├── espnow_wifi/        ← ESP32 Gateway (WiFi + MQTT + ESP-NOW)
│   └── espnow_wifi.ino
├── espnow_only/        ← ESP32 Sensor (leitura de corrente + ESP-NOW)
│   └── espnow_only.ino
├── teste_mac/          ← Sketch auxiliar para descobrir MAC address
│   └── teste_mac.ino
└── README.md
```

## Hardware Necessário

| Qtd | Componente | Função |
|-----|-----------|--------|
| 2x | ESP32-WROOM-32 | Microcontroladores |
| 1x | SCT-013-030 | Sensor de corrente não-invasivo (30A) |
| 2x | Resistor 10kΩ | Divisor de tensão (bias 1.65V) |
| 1x | Capacitor 10µF | Filtro do bias |
| 1x | Resistor 33Ω | Carga do SCT-013 |

## Circuito do Sensor (SCT-013 → ESP32)

O ADC da ESP32 lê 0-3.3V. O SCT-013 gera sinal AC. O circuito de bias centraliza o sinal em 1.65V:

```
3.3V ──[10kΩ]──┬──[10kΩ]── GND      ← divisor: cria 1.65V
                │
                ├── [10µF] ── GND     ← estabiliza o bias
                │
                ├── GPIO 34           ← leitura ADC da ESP32
                │
          SCT-013 (com 33Ω)          ← sinal AC oscila em torno de 1.65V
```

### Conexão do SCT-013:

```
SCT-013 pino 1 ──[33Ω]──┐
                          ├── GPIO 34
SCT-013 pino 2 ── GND   │
```

> ⚠️ O SCT-013 **abraça** o cabo de energia do equipamento. Não é necessário cortar nenhum fio.

## Passo a Passo de Configuração

### 1. Instalar Arduino IDE

```bash
# Linux
./arduino-ide_2.x.x_Linux_64bit.AppImage --no-sandbox
```

### 2. Configurar Arduino IDE

1. **File → Preferences → Additional Board Manager URLs:**
   ```
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
2. **Tools → Board → Boards Manager** → instalar `esp32 by Espressif`
3. **Tools → Manage Libraries** → instalar `PubSubClient` (by Nick O'Leary)
4. **Tools → Board** → selecionar `ESP32 Dev Module`

### 3. Permissão da porta USB (Linux)

```bash
sudo usermod -aG dialout $USER
sudo chmod 666 /dev/ttyUSB0
```

### 4. Descobrir MAC Address de cada ESP32

1. Abra `teste_mac/teste_mac.ino`
2. Grave em cada ESP32 separadamente
3. Abra Serial Monitor (115200 baud) e aperte **EN** (reset)
4. Anote o MAC de cada uma

### 5. Configurar o Gateway (`espnow_wifi/espnow_wifi.ino`)

Edite a seção `// === CONFIGURAR ===`:

```cpp
const char* WIFI_SSID = "NOME_DA_SUA_REDE";
const char* WIFI_PASS = "SENHA_DO_WIFI";
const char* MQTT_SERVER = "IP_DO_BROKER_MQTT";
const int MQTT_PORT = 1883;
uint8_t peerMAC[] = {0xXX, 0xXX, 0xXX, 0xXX, 0xXX, 0xXX}; // MAC da ESP32 SENSOR
```

### 6. Configurar o Sensor (`espnow_only/espnow_only.ino`)

Edite a seção `// === CONFIGURAR ===`:

```cpp
uint8_t peerMAC[] = {0xXX, 0xXX, 0xXX, 0xXX, 0xXX, 0xXX}; // MAC da ESP32 GATEWAY
int wifiChannel = X; // canal WiFi que o gateway imprime no Serial Monitor
```

### 7. Gravar os Sketches

1. Grave `espnow_wifi.ino` na ESP32 **Gateway**
2. Abra Serial Monitor → anote o canal WiFi (ex: `Canal: 2`)
3. Coloque esse canal no `espnow_only.ino`
4. Grave `espnow_only.ino` na ESP32 **Sensor**

## Formato dos Dados (JSON via MQTT)

Tópico: `zabbix/sensores`

```json
{
  "device": "robo_01",
  "corrente": 4.52,
  "potencia": 994.4,
  "status": "ligado"
}
```

| Campo | Descrição |
|-------|-----------|
| `device` | Identificador do equipamento |
| `corrente` | Corrente RMS em Amperes |
| `potencia` | Potência aparente estimada (corrente × 220V) |
| `status` | `"ligado"` se corrente > 0.1A, senão `"desligado"` |

## Funcionalidades

### Buffer Offline (Gateway)

Se o WiFi ou MQTT cair, o gateway:
- Armazena até **200 mensagens** na memória NVS (flash)
- Os dados **sobrevivem a reboot**
- Quando reconecta, envia tudo automaticamente

### Reconexão Automática

- WiFi reconecta automaticamente se cair
- MQTT tenta reconectar a cada 5 segundos

## Integração com Zabbix

### Opção A: MQTT Agent (Zabbix 6.0+)

Criar item no host:
- **Type**: MQTT agent
- **MQTT topic**: `zabbix/sensores`
- **Preprocessing**: JSONPath `$.corrente`

### Opção B: Zabbix Trapper + Script Bridge

Usar um script que lê do MQTT e envia via `zabbix_sender`.

## Troubleshooting

| Problema | Solução |
|----------|---------|
| MAC aparece `00:00:00:00:00:00` | Use o sketch `teste_mac/teste_mac.ino` |
| Serial Monitor mostra lixo | Mude baud rate para **115200** |
| `nan` nos valores | Normal sem sensor conectado; com a correção mostra 0 |
| ESP-NOW mostra `FALHOU` | Verifique se o canal WiFi está igual nas duas |
| MQTT não conecta | Verifique IP do broker e se porta 1883 está acessível |
| Porta USB não encontrada | `sudo chmod 666 /dev/ttyUSB0` |

## Tecnologias

- **ESP-NOW**: Protocolo Espressif, comunicação direta via rádio 2.4GHz sem roteador
- **MQTT**: Protocolo leve de mensageria (broker Mosquitto)
- **Arduino Framework**: Para programação das ESP32
- **PubSubClient**: Biblioteca MQTT para Arduino

## Licença

MIT
