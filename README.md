# Evil-Cardputer-CCTV-Only

[Portugues](#portugues) | [English](#english)

---

## Portugues

### Sobre o Projeto
Firmware focado em monitoramento e analise **CCTV** para **M5Stack Cardputer / Cardputer ADV (ESP32-S3)**.

### Hardware Suportado
- **M5Stack Cardputer / Cardputer ADV** (ESP32-S3)
- Display ST7789 (240x135) e teclado integrados

### Estrutura
```text
.gitignore
Evil-Cardputer-CCTV.bin
  Cardputer_CCTV_Clean/
    Cardputer_CCTV_Clean.ino
```

### Compilacao e Gravacao (PlatformIO)
```bash
git clone <URL_DO_REPOSITORIO>
cd Evil-Cardputer-CCTV-Only
pio run
pio run --target upload
```

### Privacidade e Seguranca
- Nenhuma senha, token ou IP privado esta gravado no codigo-fonte.
- Credenciais de rede e parametros sao inseridos no dispositivo e salvos localmente na memoria NVS do ESP32-S3.

---

## English

### About the Project
Firmware focused on **CCTV** monitoring and analysis for **M5Stack Cardputer / Cardputer ADV (ESP32-S3)**.

### Supported Hardware
- **M5Stack Cardputer / Cardputer ADV** (ESP32-S3)
- Built-in ST7789 display (240x135) and keyboard

### Structure
```text
.gitignore
Evil-Cardputer-CCTV.bin
  Cardputer_CCTV_Clean/
    Cardputer_CCTV_Clean.ino
```

### Build & Flash (PlatformIO)
```bash
git clone <REPOSITORY_URL>
cd Evil-Cardputer-CCTV-Only
pio run
pio run --target upload
```

### Privacy & Security
- No passwords, tokens, or private IPs are hardcoded in the source code.
- Network credentials and parameters are entered on-device and stored locally in the ESP32-S3 NVS flash.
