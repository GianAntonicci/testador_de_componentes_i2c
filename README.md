# CYD ESP32-S3 — Testador de Componentes I2C

Firmware de bancada para **CYD preta baseada em ESP32-S3** (família **ES3C28P**, display 2.8" 320×240 IPS `ILI9341` + touch capacitivo `FT6336`) para diagnosticar o barramento I2C, identificar chips por endereço, registrador `WHO_AM_I` e sondagem de protocolo, e executar testes funcionais automáticos apenas nos módulos conectados.

---

## Hardware e Pinagem

- **Placa / MCU:** CYD preta com **ESP32-S3** (`esp32-s3-devkitc-1`, USB-C nativo via USB-Serial/JTAG)
- **Alimentação de módulos:** somente **3.3V** (nunca ligar 5V direto nos GPIOs)
- **Operação sem hot-plug:** desligue a alimentação da placa antes de conectar ou desconectar módulos no barramento I2C

### Mapa de Pinos (centralizado em `include/board_config.h`)

| Interface | Função | GPIO | Observação |
| :--- | :--- | :---: | :--- |
| **I2C Externo (`Wire1`)** | `SDA` | `14` | JST 4 pinos livre (`IO2/IO3/IO14/IO21`) — barramento de testes |
| **I2C Externo (`Wire1`)** | `SCL` | `21` | Clock `100 kHz`, timeout `50 ms` (`3.3V` e `GND` do `CN1` ou UART) |
| **Touch Capacitivo (`Wire`)** | `SDA` / `SCL` | `16` / `15` | Barramento dedicado onboard (`FT6336` @ `0x38`) |
| **Touch Controle** | `INT` / `RST` | `17` / `18` | Isolado do barramento de testes |
| **Display SPI** | `MOSI` / `SCLK` / `MISO` | `11` / `12` / `13` | `ILI9341_2_DRIVER`, `USE_FSPI_PORT=1` |
| **Display Controle** | `CS` / `DC` / `BL` | `10` / `46` / `45` | `RST=-1`, `TFT_INVERSION_ON=1` |

> **Barramentos I2C isolados:** o touch capacitivo (`FT6336` @ `0x38`) roda isolado no `Wire` (`IO16/IO15`), enquanto o scanner e todos os testes de bancada rodam no `Wire1` (`IO14/IO21`). Isso libera todos os endereços `0x01–0x7F` para módulos externos (inclusive **`0x38` do AHT10/AHT20** e `0x18`) e mantém o touch funcionando mesmo em caso de curto-circuito no barramento de testes.

---

## Telas e Funcionalidades

A interface roda em modo paisagem (`320×240`) com tema em tons de preto e botões coloridos por função:

1. **Home (Menu Principal)** — cabeçalho fixo com status do barramento (`I2C OK`, `SEM DISP.`, `CURTO SDA/SCL`, `ERRO BUS`) e grade 2×2 de acesso rápido às telas. Em caso de falha ou conflito do touch no barramento `Wire`, o bloco `DIAGNOSTICO` exibe o alerta (`TOUCH OFF` / `CONFLITO 0x38`) diretamente na Home.
2. **Scanner I2C (Azul)** — varre `0x01–0x7F` em tempo real no `Wire1`, desambigua endereços compartilhados via `DeviceKind` (`0xD0` em `0x76`/`0x77` para `BME280`/`BMP280`; `0x75` em `0x68`/`0x69` para `MPU6050`/`MPU6500`/`MPU9250` vs `DS3231`; CRC-8 em `0x44`/`0x45` para `SHT3x` vs `INA219`). Botão `RE-SCAN` para nova varredura imediata.
3. **Testes Funcionais (Verde)** — exibe apenas os módulos conectados/ativos (com paginação `< ANT` / `TESTAR` / `PROX >` quando há mais de 3 ativos simultaneamente), com inicialização condicional (*lazy init*) e *debounce* de 3 falhas consecutivas:
   - **SSD1306 (`0x3C`/`0x3D`):** inicializa o OLED 128×64 e desenha tela de confirmação; `TESTAR` alterna normal/invertido + contador.
   - **LCD I2C PCF8574 (`0x27`/`0x3F`):** driver HD44780 4-bit para 16×2/20×4; escreve tela de teste e alterna o backlight no `TESTAR`.
   - **BMP280 (`0x76`/`0x77`, ID `0x58`):** temperatura (°C) e pressão atmosférica (hPa).
   - **BME280 (`0x76`/`0x77`, ID `0x60`):** temperatura (°C) e umidade (%RH).
   - **AHT10 / AHT20 (`0x38`):** temperatura (°C) e umidade (%RH).
   - **SHT3x (`0x44`/`0x45`):** temperatura (°C) e umidade (%RH) com validação CRC-8.
   - **MPU6050 / MPU6500 / MPU9250 (`0x68`/`0x69`):** aceleração X/Y/Z (g) e temperatura interna (°C).
   - **DS3231 RTC (`0x68`):** hora/data e temperatura interna (°C).
   - **ADS1115 (`0x48`–`0x4B`):** ADC 16-bit (leitura contínua AIN0/AIN1; `TESTAR` lê os 4 canais AIN0–AIN3).
   - **BH1750 (`0x23`/`0x5C`):** luminosidade ambiente (lux).
   - **INA219 (`0x40`/`0x41`/`0x44`/`0x45`):** tensão do barramento (V) e corrente (mA, shunt 0,1 Ω).
   - **AT24Cxx EEPROM (`0x50`–`0x57`):** leitura sequencial 100% não-destrutiva de 4 bytes (segura para famílias 8-bit e 16-bit).
4. **Serial Log (Laranja)** — terminal rolável em tela cheia com buffer circular de 48 linhas (timestamp `[MM:SS]` + cor por nível), espelhado na `Serial` USB (`115200`). Controles `SUBIR`, `DESCER` e `LIMPAR`.
5. **Diagnóstico (Roxo)** — exibe status do barramento, nível lógico de `SDA`/`SCL` (`Wire1`), clock (`100 kHz`), timeout (`50 ms`), contagem de scans, erros/timeouts e status do touch `FT6336` (`OK` / `OFF` / `CONFLITO 0x38`). Botão `RE-CHECK` para nova checagem elétrica.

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
│   ├── board_config.h               # Pinos (Wire touch + Wire1 testes), clock I2C e orientação
│   ├── i2c_bus.h                    # Diagnóstico elétrico, scanner 0x01–0x7F e DeviceKind
│   ├── log_buffer.h                 # Buffer circular de log + espelhamento na Serial USB
│   ├── ui_manager.h                 # UI multi-tela 320x240 (TFT_eSPI), paginação e hitboxes
│   ├── device_tester.h              # Interface base para drivers de teste funcional
│   ├── test_manager.h               # Orquestrador (até 16 testers) com lazy init e debounce
│   ├── touch_ft6336.h               # Driver I2C do touch FT6336 (Wire dedicado + detecção de falhas)
│   └── testers/
│       ├── ssd1306_tester.h         # OLED SSD1306 (0x3C/0x3D)
│       ├── lcd_pcf8574_tester.h     # LCD 16x2/20x4 via PCF8574 (0x27/0x3F)
│       ├── bmp280_tester.h          # BMP280 temp + pressão (0x76/0x77, ID 0x58)
│       ├── bme280_tester.h          # BME280 temp + umidade (0x76/0x77, ID 0x60)
│       ├── aht20_tester.h           # AHT10/AHT20 temp + umidade (0x38)
│       ├── sht3x_tester.h           # SHT3x temp + umidade com CRC-8 (0x44/0x45)
│       ├── mpu6050_tester.h         # MPU6050/6500/9250 acelerômetro + temp (0x68/0x69)
│       ├── ds3231_tester.h          # DS3231 RTC + temp (0x68)
│       ├── ads1115_tester.h         # ADS1115 ADC 4 canais (0x48–0x4B)
│       ├── bh1750_tester.h          # BH1750 luminosidade em lux (0x23/0x5C)
│       ├── ina219_tester.h          # INA219 tensão + corrente (0x40/0x41/0x44/0x45)
│       └── eeprom24c_tester.h       # AT24Cxx EEPROM leitura não-destrutiva (0x50–0x57)
└── src/                             # Implementações correspondentes + src/main.cpp
```

---

## Como Adicionar Novos Testes de Componentes

1. Adicione o novo `DeviceKind` e a identificação em `include/i2c_bus.h` e `src/i2c_bus.cpp`.
2. Crie uma nova classe herdando de `DeviceTester` (`include/device_tester.h`) usando **`Wire1`** (nunca chame `Wire1.begin()` dentro do tester).
3. Coloque o header em `include/testers/` e a implementação em `src/testers/`.
4. Instancie o novo tester em `src/main.cpp` e registre-o com `testManager.registerTester(&meuTester)` antes do scan inicial (`TestManager::MAX_TESTERS = 16`).

---

## Ajustes Rápidos de Hardware

- **Pinos do barramento externo (`Wire1`):** ajuste `PIN_I2C_SDA` e `PIN_I2C_SCL` em `include/board_config.h`.
- **Eixos do touch invertidos:** ajuste `TOUCH_SWAP_XY`, `TOUCH_INVERT_X` e `TOUCH_INVERT_Y` em `include/board_config.h`.
- **Cores invertidas no display:** altere `-DTFT_INVERSION_ON=1` em `platformio.ini`.
- **Placa com ponte CH340/CP2102 em vez de USB nativo:** altere `-DARDUINO_USB_CDC_ON_BOOT=0` em `platformio.ini`.
