# Evil-Cardputer-CCTV-Only

[Português](#português) | [English](#english)

---

## Português

### Sobre o Projeto
Firmware dedicado à visualização e varredura de câmeras **CCTV (MJPEG/HTTP)** com gerenciamento integrado de redes **Wi-Fi** para **M5Stack Cardputer / Cardputer ADV (ESP32-S3)**, com interface travada em modo horizontal (`240x135`).

### Funcionalidades
- **CCTV Live Viewer:** Reprodução de streams MJPEG/HTTP diretamente na tela do Cardputer.
- **CCTV Scanner:** Varredura de câmeras na rede local ou por IP específico, salvando os streams encontrados no cartão SD.
- **Configurações CCTV:** Cadastro manual de URLs pelo teclado, abertura de stream direto ou limpeza da lista salva.
- **Gerenciador Wi-Fi:** Busca de redes próximas, troca rápida entre redes salvas e conexão manual (SSID oculto), com reconexão automática no boot.

### Hardware Suportado
- **M5Stack Cardputer / Cardputer ADV** (ESP32-S3)
- Display ST7789 (`240x135`, orientação horizontal) e teclado físico integrados
- Cartão microSD (recomendado para persistência de streams e redes)

### Estrutura do Repositório
```text
.gitignore
README.md
Evil-Cardputer-CCTV.bin          # Binário pronto para M5Launcher
Cardputer_CCTV_Clean/
  └── Cardputer_CCTV_Clean.ino   # Código-fonte isolado
```

### Organização do Cartão microSD e Arquivo `CCTV_live.txt`
O firmware cria e lê automaticamente a seguinte estrutura na raiz do cartão microSD:

```text
SD:/
├── cctv/
│   └── Evil-Cardputer-CCTV.bin  # Binário para carregar via M5Launcher
└── evil/
    ├── wifi_saved.txt           # Redes Wi-Fi salvas (gerado pelo firmware)
    ├── tmp/                     # Buffer temporário de frames JPEG
    └── CCTV/
        ├── CCTV_live.txt        # Lista de URLs para o CCTV Live Viewer
        └── CCTV_scan.txt        # Log de câmeras detectadas pelo Scanner
```

#### Como formatar o `/evil/CCTV/CCTV_live.txt`
Crie o arquivo de texto puro em `/evil/CCTV/CCTV_live.txt` seguindo estas regras:
- **Uma URL por linha** (formato `http://IP:PORTA/caminho` ou `Nome|http://IP:PORTA/caminho`).
- Linhas em branco e linhas iniciadas com `#` são ignoradas (comentários).
- Você também pode adicionar novas URLs diretamente pelo teclado do Cardputer no menu **CCTV Configuracoes (URLs / SD)**.

Exemplo de conteúdo para `/evil/CCTV/CCTV_live.txt`:
```text
# Lista de cameras MJPEG / HTTP
[http://192.0.2.10:8080/video](http://192.0.2.10:8080/video)
[http://192.0.2.15/mjpeg.cgi](http://192.0.2.15/mjpeg.cgi)
Camera Entrada|[http://198.51.100.20:8081/stream](http://198.51.100.20:8081/stream)
```

### Controles
- **`;` / `.`**: Navegar para cima / baixo nos menus
- **`Enter`**: Selecionar / Confirmar
- **`Fn + `` ` `` (Esc)**: Voltar / Cancelar

### Instalação e Compilação

#### Opção 1: Via M5Launcher (Recomendado)
1. Copie `Evil-Cardputer-CCTV.bin` para o cartão microSD (ex.: `/cctv/Evil-Cardputer-CCTV.bin`).
2. Abra o **M5Launcher** no Cardputer, selecione o arquivo `.bin` e confirme a instalação.

#### Opção 2: Compilação via `arduino-cli`
```bash
git clone <URL_DO_REPOSITORIO>
cd Evil-Cardputer-CCTV-Only
arduino-cli compile \
  --fqbn "esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app,PSRAM=enabled" \
  Cardputer_CCTV_Clean
```

### Privacidade e Segurança
- Nenhuma senha, token ou IP privado está gravado no código-fonte.
- Credenciais de rede e parâmetros são inseridos no dispositivo e salvos localmente na memória NVS do ESP32-S3 e no cartão microSD.

---

## English

### About the Project
Dedicated firmware for **CCTV (MJPEG/HTTP)** live viewing and scanning with built-in **Wi-Fi** management for **M5Stack Cardputer / Cardputer ADV (ESP32-S3)**, locked in landscape orientation (`240x135`).

### Features
- **CCTV Live Viewer:** Plays MJPEG/HTTP camera streams directly on the Cardputer screen.
- **CCTV Scanner:** Scans local networks or target IPs for active camera streams and logs them to the SD card.
- **CCTV Settings:** Add stream URLs via the built-in keyboard, open a direct stream URL, or clear the saved list.
- **Wi-Fi Manager:** Scan nearby networks, switch between saved credentials, or connect manually to hidden SSIDs, with auto-reconnect on boot.

### Supported Hardware
- **M5Stack Cardputer / Cardputer ADV** (ESP32-S3)
- Built-in ST7789 display (`240x135`, landscape) and physical keyboard
- microSD card (recommended for stream lists and Wi-Fi persistence)

### Repository Structure
```text
.gitignore
README.md
Evil-Cardputer-CCTV.bin          # Prebuilt binary for M5Launcher
Cardputer_CCTV_Clean/
  └── Cardputer_CCTV_Clean.ino   # Standalone source code
```

### microSD Card Layout & `CCTV_live.txt` Setup
The firmware reads and maintains the following directory tree at the root of the microSD card:

```text
SD:/
├── cctv/
│   └── Evil-Cardputer-CCTV.bin  # Binary loaded via M5Launcher
└── evil/
    ├── wifi_saved.txt           # Saved Wi-Fi networks (auto-generated)
    ├── tmp/                     # Temporary JPEG frame buffer
    └── CCTV/
        ├── CCTV_live.txt        # Stream URL list for CCTV Live Viewer
        └── CCTV_scan.txt        # Log of cameras found by the Scanner
```

#### How to format `/evil/CCTV/CCTV_live.txt`
Create a plain text file at `/evil/CCTV/CCTV_live.txt` using these rules:
- **One stream URL per line** (`http://IP:PORT/path` or `Label|http://IP:PORT/path`).
- Blank lines and lines starting with `#` are treated as comments and ignored.
- You can also append URLs directly from the Cardputer keyboard under **CCTV Configuracoes (URLs / SD)**.

Example `/evil/CCTV/CCTV_live.txt`:
```text
# MJPEG / HTTP camera list
[http://192.0.2.10:8080/video](http://192.0.2.10:8080/video)
[http://192.0.2.15/mjpeg.cgi](http://192.0.2.15/mjpeg.cgi)
Front Gate|[http://198.51.100.20:8081/stream](http://198.51.100.20:8081/stream)
```

### Controls
- **`;` / `.`**: Move up / down in menus
- **`Enter`**: Select / Confirm
- **`Fn + `` ` `` (Esc)**: Back / Cancel

### Installation & Build

#### Option 1: Via M5Launcher (Recommended)
1. Copy `Evil-Cardputer-CCTV.bin` to your microSD card (e.g., `/cctv/Evil-Cardputer-CCTV.bin`).
2. Boot into **M5Launcher** on the Cardputer, select the `.bin` file, and install.

#### Option 2: Build with `arduino-cli`
```bash
git clone <REPOSITORY_URL>
cd Evil-Cardputer-CCTV-Only
arduino-cli compile \
  --fqbn "esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app,PSRAM=enabled" \
  Cardputer_CCTV_Clean
```

### Privacy & Security
- No passwords, tokens, or private IPs are hardcoded in the source code.
- Network credentials and parameters are entered on-device and stored locally in the ESP32-S3 NVS flash and microSD card.
