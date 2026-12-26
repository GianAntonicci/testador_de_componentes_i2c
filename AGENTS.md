# AGENTS.md — CYD I2C Component Tester

## 1. Visão Geral do Projeto
Testador de componentes I2C de bancada rodando em uma **CYD (Cheap Yellow Display / ESP32-2432S028)**.
O objetivo é conectar módulos I2C no conector `CN1` (com a alimentação desligada durante a troca), detectar automaticamente os dispositivos no barramento, exibir um **Serial Monitor / log rolável** e o **estado do barramento/componente** na tela, e executar **testes funcionais condicionais** apenas para os componentes efetivamente conectados.

## 2. Hardware e Premissas de Bancada
- **Placa:** ESP32-2432S028 (CYD)
- **Conector I2C (`CN1` / JST 1.25mm - 4 pinos):**
  - `GND`
  - `3.3V` (somente módulos 3.3V; não conectar 5V direto nos GPIOs)
  - `GPIO 22` -> `SCL`
  - `GPIO 27` -> `SDA`
  - *(Nota: sempre conferir a serigrafia da revisão da placa antes de ligar).*
- **Operação sem hot-plug:** O usuário desliga a alimentação antes de conectar ou desconectar componentes. O firmware deve fazer um *boot check* limpo logo na inicialização e manter monitoramento estável no `loop()`.
- **Resistores:** Não assumir resistores externos obrigatórios. Usar `INPUT_PULLUP` interno apenas para checagem/fallback e confiar nos pull-ups dos módulos breakout comerciais.

## 3. Stack e Ambiente
- **Framework:** Arduino (via PlatformIO)
- **Bibliotecas principais:**
  - `Wire.h` (nativa)
  - `TFT_eSPI` (configurada para o display da CYD)
  - Drivers leves ou bibliotecas específicas (`Adafruit_SSD1306`, `Adafruit_BME280`, etc.) apenas para os módulos com teste funcional habilitado.
- **Organização de código:** Modularizar lógica de barramento, registro de dispositivos, drivers de teste condicional e renderização de UI (evitar despejar tudo em `main.cpp`).

## 4. Requisitos Funcionais
1. **Diagnóstico de Barramento (Boot & Runtime):**
   - Checar se `SDA` (27) ou `SCL` (22) estão presos em `LOW` (curto-circuito ou travamento) antes/durante a varredura.
   - Configurar `Wire.setTimeOut(50)` e clock inicial seguro em `100kHz` (`Wire.setClock(100000)`).
2. **I2C Scanner em Tempo Real:**
   - Varrer endereços `0x01` a `0x7F`.
   - Reportar códigos de erro de `Wire.endTransmission()` (ex: `0` = OK/ACK, `2` = NACK endereço, `4` = erro no barramento/timeout).
   - Mapear endereços comuns para nomes legíveis (ex: `0x3C` SSD1306, `0x76/0x77` BMP280/BME280, `0x68` MPU6050/DS3231, `0x27` PCF8574/LCD, `0x48` ADS1115).
3. **Diferenciação por Chip ID (`WHO_AM_I`):**
   - Não depender apenas do endereço. Ex.: em `0x76`/`0x77`, ler o registrador `0xD0` para distinguir `BME280` (`0x60`) de `BMP280` (`0x58`).
4. **Testes Funcionais Condicionais (Lazy Init):**
   - Inicializar o driver de um componente **somente** quando ele for detectado no barramento.
   - Manter flags de estado (`ready`) por dispositivo.
   - Aplicar debounce de desconexão (exigir 2–3 falhas consecutivas antes de resetar `ready`).
   - Exemplos obrigatórios:
     - **SSD1306 (`0x3C`):** inicializar e exibir padrão/texto de teste no próprio OLED.
     - **BME280 (`0x76`/`0x77`, ID `0x60`):** inicializar e exibir temperatura e umidade em tempo real na tela da CYD e no log.
5. **Interface na Tela da CYD:**
   - Cabeçalho com status geral do barramento (`OK`, `CURTO SDA/SCL`, `NENHUM DISPOSITIVO`).
   - Lista/card dos dispositivos detectados e seus valores de teste (quando aplicável).
   - Área de **log rolável (estilo Serial Monitor)** usando buffer circular em memória (timestamp/ciclo, endereço, status, erros).
   - Controles **touch** para ações pontuais (ex: re-escanear, limpar log, disparar teste manual do componente detectado).

## 5. Passo a Passo de Implementação
Execute na ordem abaixo, respeitando as regras de Git para cada tarefa:

- **Tarefa 1 — Setup do Projeto PlatformIO**
  - Configurar `platformio.ini` para a CYD (`ESP32-2432S028`), flags do `TFT_eSPI`, velocidade serial (`115200`) e dependências.
  - Garantir estrutura de pastas limpa (`src/`, `include/`, `lib/`).
- **Tarefa 2 — Módulo de Diagnóstico e Scanner I2C**
  - Criar módulo responsável por checar linhas `SDA`/`SCL`, configurar `Wire` (`100kHz` + timeout), varrer `0x01–0x7F`, mapear nomes conhecidos e ler registradores de ID (`readReg`).
- **Tarefa 3 — Interface Visual e Log Rolável (Serial Monitor na Tela)**
  - Implementar layout na `TFT_eSPI` (orientação paisagem `setRotation(1)`): cabeçalho de status, área de dispositivos e terminal rolável com buffer circular.
  - Replicar todas as mensagens importantes também na `Serial` USB.
- **Tarefa 4 — Gerenciador de Testes Condicionais (Lazy Init + Debounce)**
  - Implementar arquitetura extensível de handlers (`detect()`, `init()`, `update()`, `reset()`).
  - Adicionar controle de estado com debounce de desconexão.
- **Tarefa 5 — Testes Funcionais Iniciais (SSD1306 e BME280)**
  - Integrar teste do `SSD1306` (exibir tela de confirmação no OLED).
  - Integrar teste do `BME280` (confirmar ID `0x60` no registrador `0xD0` e exibir temperatura/umidade).
- **Tarefa 6 — Controles Touch**
  - Integrar leitura do touch da CYD para botões de re-scan, limpar log e executar teste manual do componente ativo.

## 6. Regras de Git e Fluxo de Trabalho (Obrigatório)
- **Branches:**
  - **NUNCA** commitar ou trabalhar diretamente na branch `main`.
  - Criar uma **branch nova para cada tarefa** (ex: `feat/setup-platformio`, `feat/i2c-scanner`, `feat/ui-serial-log`).
  - Se uma tarefa tiver **subtarefas**, todas devem ser feitas na **mesma branch** da tarefa pai.
- **Commits:**
  - Exatamente **1 commit por tarefa** concluída (agrupar subtarefas no único commit da tarefa, salvo instrução explícita em contrário).
  - Usar Conventional Commits (`feat:`, `fix:`, `chore:`, `build:`, `refactor:`, `test:`).
- **Merge:**
  - Sempre que o usuário pedir um **merge**, fazer o merge para a branch **`dev`** (nunca para `main`).
  - Se a branch `dev` ainda não existir localmente/remotamente, informar antes ou criá-la a partir da base correta.
- **Push e PR:**
  - Não fazer `git push` ou abrir PR automaticamente sem autorização explícita do usuário.
- **Zero Co-autoria:**
  - **PROIBIDO** incluir `Co-authored-by:` ou qualquer atribuição de agente/IA nas mensagens de commit, código, comentários ou PRs.

## 7. Restrições de Código
- Não usar `delay()` longo bloqueando o `loop()` e a resposta do touch (preferir temporizadores com `millis()`).
- Manter código limpo, sem comentários óbvios ou boilerplate genérico.
- Validar compilação (`pio run`) ao final de cada tarefa antes de realizar o commit.