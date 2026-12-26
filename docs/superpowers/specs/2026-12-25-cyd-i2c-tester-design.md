# Design: CYD ESP32-S3 I2C Component Tester

**Data:** 2026-12-25
**Target:** CYD preta baseada em ESP32-S3 (família ES3C28P, display 2.8" 320×240 ILI9341 + touch capacitivo FT6336)

---

## 1. Intenção e Motivação
Construir um testador de bancada I2C autônomo em uma placa CYD ESP32-S3 para diagnosticar módulos 3.3V conectados ao barramento I2C (`SDA=IO16`, `SCL=IO15`, sem hot-plug). Ao ligar a placa, o firmware faz o diagnóstico elétrico do barramento, identifica dispositivos por endereço e registrador `WHO_AM_I`, executa testes funcionais condicionais apenas nos módulos presentes e oferece uma interface limpa em **múltiplas telas** operada por touch capacitivo — evitando poluição visual na tela de 2.8".

## 2. Objetivos, Não-Objetivos e Anti-Objetivos
### Objetivos
- Diagnosticar o barramento I2C no boot e em tempo de execução (`SDA`/`SCL` presos em `LOW`, timeout `50ms`, clock `100kHz`).
- Varrer `0x01–0x7F`, reportar erros de `Wire.endTransmission()`, mapear nomes comuns e diferenciar chips por `WHO_AM_I` (ex.: `0xD0` em `0x76`/`0x77`: `0x60` = BME280, `0x58` = BMP280).
- Reconhecer e etiquetar dispositivos *onboard* no barramento compartilhado `IO16/IO15` (`0x38` Touch FT6336, `0x18` Audio ES8311) para não poluírem os testes de componentes externos nem quebrarem o touch.
- Executar testes funcionais com *lazy init* e *debounce* de desconexão (2–3 falhas consecutivas) via arquitetura extensível de handlers, com suporte inicial a **SSD1306 (`0x3C`)** e **BME280 (`0x76`/`0x77`, ID `0x60`)**.
- Interface multi-tela na `TFT_eSPI` (paisagem 320×240) controlada por botões grandes de touch capacitivo, com log rolável estilo Serial Monitor (buffer circular) replicado na `Serial` USB (`115200`).
- Seguir estritamente o fluxo Git do `AGENTS.md`: 6 tarefas em sequência, 1 branch e 1 Conventional Commit por tarefa, sem co-autoria, compilando (`pio run`) antes de cada commit.

### Não-Objetivos
- Hot-plug de módulos I2C (o usuário sempre desliga a alimentação antes de trocar o módulo).
- Suporte a módulos 5V diretos nos GPIOs.
- Persistência em flash/SD dos logs ou configurações.

### Anti-Objetivos
- Tela única poluída com todos os painéis espremidos ao mesmo tempo.
- Travamentos no `loop()` por `delay()` longos ou falta de timeout no I2C.
- Falha no touch capacitivo causada por operações de diagnóstico de barramento no `IO15/IO16`.

---

## 3. Restrições de Hardware e Plataforma
- **MCU / Board PlatformIO:** `esp32-s3-devkitc-1` (`platform = espressif32`, `framework = arduino`). Como a ES3C28P usa USB-C nativo do ESP32-S3 (sem ponte CH340/CP2102), configurar `-DARDUINO_USB_MODE=1` e `-DARDUINO_USB_CDC_ON_BOOT=1` para rotear `Serial` na USB *(decisão assumida — se a placa tiver chip CH340/CP2102, basta alterar `ARDUINO_USB_CDC_ON_BOOT=0`)*.
- **Pinagem centralizada em `include/board_config.h` (padrão ES3C28P):**
  - Display SPI (`ILI9341_2_DRIVER`, 320×240, `setRotation(1)`):
    - `TFT_MOSI = 11`, `TFT_SCLK = 12`, `TFT_MISO = 13`, `TFT_CS = 10`, `TFT_DC = 46`, `TFT_RST = -1`, `TFT_BL = 45`
  - Barramento I2C compartilhado (conector externo + touch capacitivo onboard):
    - `I2C_SDA = 16`, `I2C_SCL = 15`, `I2C_FREQ = 100000`, `I2C_TIMEOUT_MS = 50`
  - Touch Capacitivo (`FT6336U`, endereço I2C `0x38`):
    - `TOUCH_INT = 17`, `TOUCH_RST = 18`
- **Cuidado com barramento compartilhado:**
  - Antes de `Wire.begin(I2C_SDA, I2C_SCL)`, checar `SDA`/`SCL` com `INPUT_PULLUP` para detectar curto em `LOW`.
  - Em runtime, não chamar `pinMode` destrutivo no `Wire` ativo sem reinicializar `Wire`; detectar travamento via erros `Wire.endTransmission()` / `timeout` e estado das linhas somente em re-check explícito (re-inicializando `Wire` em seguida).
  - Dispositivos onboard (`0x38`, `0x18`) são marcados com `isOnboard = true`: aparecem sinalizados como `[INT]` no Scanner, mas não entram na contagem de "dispositivos externos em teste" nem disparam testes de bancada.

---

## 4. Abordagens Consideradas
1. **Abordagem A — Bibliotecas Adafruit + Handlers Modulares (Escolhida pelo usuário):**
   - `Adafruit_SSD1306` (+ `Adafruit_GFX`) e `Adafruit_BME280` encapsulados atrás de uma interface comum `DeviceTester`.
   - Driver leve e direto em `Wire` para o touch capacitivo `FT6336` (`0x38`), evitando conflitos de segunda instância I2C e removendo a dependência não utilizada `XPT2046_Touchscreen`.
   - *Trade-off:* mais dependências no `platformio.ini` e binário um pouco maior, em troca de calibração confiável do BME280 e renderização simples no SSD1306.
2. **Abordagem B — Drivers I2C Próprios (Descartada):**
   - Comunicação por registradores crus para SSD1306 e BME280 sem libs Adafruit.
   - *Trade-off:* menos dependências, mas alto risco de erro na compensação do BME280 e maior custo de manutenção.

---

## 5. Arquitetura de UI Multi-Tela (Decisão do Usuário)
Orientação paisagem **320×240** (`TFT_eSPI`), redesenho por região para evitar flicker:

- **Cabeçalho fixo (y: 0..28):**
  - Na **Home:** badge de status do barramento (`I2C OK` / `CURTO` / `SEM DISP.`) + contagem de módulos externos + tag `S3`.
  - Nas **Sub-telas:** botão `[ < VOLTAR ]` à esquerda + título da tela + badge compacto de status à direita.
- **Tela 0 — Home (Menu Principal):**
  - Grade 2×2 de botões grandes (~148×92 px cada) com resumo dinâmico:
    1. **SCANNER I2C** — exibe quantos módulos externos foram detectados.
    2. **TESTES** — exibe quantos drivers ativos estão prontos (`ready`).
    3. **SERIAL LOG** — exibe total de linhas registradas no buffer.
    4. **DIAGNOSTICO** — exibe resumo `SDA/SCL` e erros de barramento.
- **Tela 1 — Scanner I2C:**
  - Lista de dispositivos encontrados (endereço hex, nome mapeado, `WHO_AM_I` quando aplicável, tag `[INT]` para onboard).
  - Barra inferior: botão `[ RE-SCAN ]`.
- **Tela 2 — Testes Funcionais:**
  - Cards dos componentes com handler ativo (ex.: `SSD1306 0x3C: OLED OK` / `BME280 0x76: 25.4C 58%`).
  - Se nenhum componente testável estiver conectado, exibe mensagem clara.
  - Barra inferior: botão `[ TESTAR ]` (executa teste manual imediato nos ativos).
- **Tela 3 — Serial Log:**
  - Área de terminal rolável (buffer circular de 48 linhas em RAM, exibindo ~10 linhas por página em fonte compacta), espelhando o que vai para `Serial`.
  - Barra inferior: `[ SUBIR ]`, `[ DESCER ]`, `[ LIMPAR ]`.
- **Tela 4 — Diagnóstico do Barramento:**
  - Exibe pinos (`SDA=16`, `SCL=15`), nível lógico medido no check, clock (`100kHz`), timeout (`50ms`), total de scans e erros de barramento (`err=4`/timeout).
  - Barra inferior: `[ RE-CHECK ]`.

---

## 6. Módulos e Divisão nas 6 Tarefas (Git Sequencial)
As 6 tarefas serão executadas em sequência, encadeando cada branch sobre a anterior a partir de `dev` (1 commit Conventional Commits por tarefa, `pio run` validado antes de cada commit; nenhum merge automático em `dev` nem `git push`):

1. **Tarefa 1 (`feat/setup-platformio`) — Setup PlatformIO & Hardware Config:**
   - Atualizar `platformio.ini` para `esp32-s3-devkitc-1`, `TFT_eSPI` flags (ES3C28P / ILI9341), remover `XPT2046_Touchscreen`, adicionar `Adafruit SSD1306`, `Adafruit GFX Library`, `Adafruit BME280 Library`, `Adafruit Unified Sensor`.
   - Criar `include/board_config.h` e esqueleto modular em `src/main.cpp`.
2. **Tarefa 2 (`feat/i2c-scanner`) — Diagnóstico e Scanner I2C (`src/i2c_bus.*`):**
   - Checagem elétrica `SDA`/`SCL`, `Wire.begin(16, 15)` + `100kHz` + `setTimeOut(50)`.
   - Varredura `0x01–0x7F` com códigos de erro, identificação por endereço + `readReg()` (`WHO_AM_I`), diferenciação `BME280`/`BMP280` e marcação de dispositivos onboard (`0x38`, `0x18`).
3. **Tarefa 3 (`feat/ui-serial-log`) — Log Circular + UI Multi-Tela (`src/log_buffer.*`, `src/ui_manager.*`):**
   - Buffer circular em memória com replicação automática para `Serial`.
   - Renderizador multi-tela (`HOME`, `SCANNER`, `TESTES`, `LOG`, `DIAGNOSTICO`) com regiões de toque padronizadas e API de navegação (`setScreen`, `handleAction`, `scrollUp/Down`).
4. **Tarefa 4 (`feat/test-manager`) — Gerenciador de Testes Condicionais (`src/test_manager.*`):**
   - Interface `DeviceTester` (`detect`, `init`, `update`, `manualTest`, `reset`, `isReady`, `getName`, `getSummary`).
   - Registro extensível de handlers, *lazy init*, ciclo não-bloqueante via `millis()` e *debounce* de desconexão (3 falhas consecutivas antes de `reset()`).
5. **Tarefa 5 (`feat/component-tests`) — Testes Funcionais SSD1306 e BME280 (`src/testers/ssd1306_tester.*`, `src/testers/bme280_tester.*`):**
   - `SSD1306Tester`: detecta `0x3C`, inicializa via `Adafruit_SSD1306` usando `&Wire`, desenha tela de confirmação (borda + título + contador/status) e atualiza no teste manual.
   - `BME280Tester`: detecta `0x76`/`0x77` confirmando `0xD0 == 0x60`, inicializa via `Adafruit_BME280` usando `&Wire`, lê temperatura/umidade periodicamente e atualiza UI + log.
6. **Tarefa 6 (`feat/touch-controls`) — Touch Capacitivo FT6336 e Integração (`src/touch_ft6336.*`):**
   - Driver leve I2C (`0x38`) com reset em `IO18`, debounce de toque via `millis()`, mapeamento de coordenadas para paisagem 320×240 (`setRotation(1)`) e ligação com todos os botões das 5 telas (`HOME`, `< VOLTAR`, `RE-SCAN`, `TESTAR`, `SUBIR`, `DESCER`, `LIMPAR`, `RE-CHECK`).

---

## 7. O Que Fica a Critério do Implementador
- Paleta de cores exata da UI (tema escuro de alto contraste recomendado), espaçamentos internos e tamanhos de fonte da `TFT_eSPI`.
- Detalhes de nomes internos de structs/helpers e frequência exata de polling do scanner em background (ex.: 2000ms) e atualização do BME280 (ex.: 2000ms).
- Flags de inversão de eixo X/Y do `FT6336` configuráveis em `include/board_config.h` para ajuste rápido caso a revisão do painel tenha eixos espelhados.
