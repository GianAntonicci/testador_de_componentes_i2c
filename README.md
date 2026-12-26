# CYD ESP32-S3 — Testador de Componentes I2C

Firmware de bancada para **CYD preta baseada em ESP32-S3** (família **ES3C28P**, display 2.8" 320×240 IPS `ILI9341` + touch capacitivo `FT6336`) para diagnosticar o barramento I2C, identificar chips por endereço e registrador `WHO_AM_I` e executar testes funcionais automáticos apenas nos módulos conectados.

---

## Hardware e Pinagem

- **Placa / MCU:** CYD preta com **ESP32-S3** (`esp32-s3-devkitc-1`, USB-C nativo via USB-Serial/JTAG)
- **Alimentação de módulos:** somente **3.3V** (nunca ligar 5V direto nos GPIOs)
- **Operação sem hot-plug:** desligue a alimentação da placa antes de conectar ou desconectar módulos no barramento I2C

### Mapa de Pinos (centralizado em `include/board_config.h`)

| Interface | Função | GPIO | Observação |
| :--- | :--- | :---: | :--- |
| **I2C (`CN1`)** | `SDA` | `16` | Compartilhado com touch capacitivo onboard |
| **I2C (`CN1`)** | `SCL` | `15` | Clock `100 kHz`, timeout `50 ms` |
| **Touch Capacitivo** | `FT6336` (`0x38`) | `INT=17`, `RST=18` | Usa o mesmo barramento `IO16/IO15` |
| **Display SPI** | `MOSI` / `SCLK` / `MISO` | `11` / `12` / `13` | `ILI9341_2_DRIVER`, `USE_FSPI_PORT=1` |
| **Display Controle** | `CS` / `DC` / `BL` | `10` / `46` / `45` | `RST=-1`, `TFT_INVERSION_ON=1` |

> **Barramento I2C compartilhado:** os chips internos da placa (`0x38` Touch `FT6336` e `0x18` Audio `ES8311`) são identificados automaticamente e etiquetados como `[INT]` no Scanner, ficando fora da contagem de módulos externos e dos testes de bancada.

---

## Telas e Funcionalidades

A interface roda em modo paisagem (`320×240`) com tema em tons de preto e botões coloridos por função:

1. **Home (Menu Principal)** — cabeçalho fixo com status do barramento (`I2C OK`, `SEM DISP.`, `CURTO SDA/SCL`, `ERRO BUS`) e grade 2×2 de acesso rápido às telas.
2. **Scanner I2C (Azul)** — varre `0x01–0x7F` em tempo real, mapeia endereços conhecidos e lê registradores `WHO_AM_I` (ex.: `0xD0` em `0x76`/`0x77` para distinguir `BME280` `0x60` de `BMP280` `0x58`; `0x75` em `0x68` para `MPU6050`/`DS3231`). Botão `RE-SCAN` para nova varredura imediata.
3. **Testes Funcionais (Verde)** — inicialização condicional (*lazy init*) com *debounce* de 3 falhas consecutivas antes de resetar um módulo desconectado:
   - **SSD1306 (`0x3C`/`0x3D`):** inicializa o OLED e desenha tela de confirmação; o botão `TESTAR` alterna o padrão visual (normal/invertido + contador).
   - **BME280 (`0x76`/`0x77`, ID `0x60`):** exibe temperatura (°C) e umidade (%RH) em tempo real na tela da CYD e registra variações no log.
4. **Serial Log (Laranja)** — terminal rolável em tela cheia com buffer circular de 48 linhas (timestamp `[MM:SS]` + cor por nível), espelhado na `Serial` USB (`115200`). Controles `SUBIR`, `DESCER` e `LIMPAR`.
5. **Diagnóstico (Roxo)** — exibe nível lógico de `SDA`/`SCL`, clock (`100 kHz`), timeout (`50 ms`), contagem de scans e erros/timeouts de barramento. Botão `RE-CHECK` para nova checagem elétrica.

---

## Como Compilar, Gravar e Monitorar

Pré-requisito: [PlatformIO Core](https://platformio.org/) instalado.

```bash
# Compilar o firmware
pio run

# Compilar e gravar na ESP32-S3 (usa /dev/ttyACM* automaticamente)
pio run -t upload

# Abrir o Serial Monitor (115200 baud)
pio device monitor
```

> Se a placa estiver em uma porta diferente de `/dev/ttyACM*`, informe explicitamente com `--upload-port /dev/ttyUSB0` (ou ajuste `upload_port` e `monitor_port` no `platformio.ini`).

---

## Estrutura do Projeto

```text
├── platformio.ini                   # Configuração ESP32-S3, flags TFT_eSPI e bibliotecas
├── include/
│   ├── board_config.h               # Pinos, clock I2C, resolução e orientação do touch
│   ├── i2c_bus.h                    # Diagnóstico elétrico, scanner 0x01–0x7F e WHO_AM_I
│   ├── log_buffer.h                 # Buffer circular de log + espelhamento na Serial USB
│   ├── ui_manager.h                 # UI multi-tela 320x240 (TFT_eSPI) e hitboxes
│   ├── device_tester.h              # Interface base para drivers de teste funcional
│   ├── test_manager.h               # Orquestrador com lazy init e debounce de desconexão
│   ├── touch_ft6336.h               # Driver leve I2C para touch capacitivo FT6336
│   └── testers/
│       ├── ssd1306_tester.h         # Teste funcional do OLED SSD1306
│       └── bme280_tester.h          # Teste funcional do sensor BME280
└── src/                             # Implementações correspondentes + src/main.cpp
```

---

## Como Adicionar Novos Testes de Componentes

1. Crie uma nova classe herdando de `DeviceTester` (`include/device_tester.h`) implementando `name()`, `detect()`, `init()`, `update()`, `manualTest()`, `reset()`, `isReady()` e `formatSummary()`.
2. Coloque o header em `include/testers/` e a implementação em `src/testers/`.
3. Instancie o novo tester em `src/main.cpp` e registre-o com `testManager.registerTester(&meuTester)` antes do scan inicial.

---

## Ajustes Rápidos de Hardware

- **Eixos do touch invertidos:** ajuste `TOUCH_SWAP_XY`, `TOUCH_INVERT_X` e `TOUCH_INVERT_Y` em `include/board_config.h`.
- **Cores invertidas no display:** altere `-DTFT_INVERSION_ON=1` em `platformio.ini`.
- **Placa com ponte CH340/CP2102 em vez de USB nativo:** altere `-DARDUINO_USB_CDC_ON_BOOT=0` em `platformio.ini`.
