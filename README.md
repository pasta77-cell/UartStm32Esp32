# ESP32 + STM32 Natural-Language LED Controller

Type a sentence like **"turn on the blue light"** in the ESP32 Serial Monitor. The ESP32 sends it to a cloud LLM (Google Gemini), checks the reply against a strict whitelist, and forwards one command over UART to an STM32, which switches an LED.

The AI only *chooses* a command. It never controls hardware directly, and both microcontrollers independently refuse anything that is not on the whitelist.

```
 Serial Monitor        ┌────────────┐   HTTPS    ┌──────────────┐
 "turn on the    ───►  │   ESP32    │ ─────────► │  Gemini API  │
  blue light"          │  DevKit V1 │ ◄───────── │ (cloud LLM)  │
                       └─────┬──────┘  "LED BLUE" └──────────────┘
                             │ whitelist check
                             │ UART 115200
                       ┌─────▼──────┐
                       │   STM32    │──► LEDs
                       │ Nucleo F411│    (second whitelist check)
                       └────────────┘
```

## Features

- Natural language to command, via Gemini (the prompt asks for English, French and Arabic input)
- Two independent safety checks: exact-match whitelist on the ESP32, and again on the STM32
- Typing a valid command directly (`LED BLUE`) works with no Wi-Fi and no AI
- Only one LED is on at a time
- Noise-safe UART receive on the ESP32 (a floating RX pin cannot flood the monitor)
- API key and Wi-Fi credentials kept in a separate `secrets.h` that is never committed
- Modular design, intended as a node for a larger local shop-management system

## Hardware

| Part | Notes |
|---|---|
| STM32 Nucleo-64 **F411RE** | Firmware built with STM32CubeIDE (HAL) |
| ESP32 **DevKit V1** (classic ESP32-WROOM-32) | Arduino IDE, board "ESP32 Dev Module" |
| 3 LEDs + resistors | 220-330 ohm in series with each LED |
| Jumper wires | 3 for the UART link |

### Wiring

| ESP32 | STM32 Nucleo |
|---|---|
| GPIO17 (TX2) | PA10 (USART1 RX) |
| GPIO16 (RX2) | PA9 (USART1 TX) |
| GND | GND |

| LED | STM32 pin |
|---|---|
| Orange | PA6 |
| Blue | PA7 |
| Yellow | PB6 |

Each LED goes from its pin through a resistor to GND. Both boards use 3.3 V logic, so no level shifter is needed. USART2 (ST-LINK USB) is used only for debug prints and early PC testing.

> **Tested on hardware:** the blue LED. The orange and yellow paths are implemented but have not been tested on real LEDs yet.

## Protocol

Plain text lines ending in a newline, 115200 baud.

| Command | Effect |
|---|---|
| `LED ORANGE` | Orange on, others off |
| `LED BLUE` | Blue on, others off |
| `LED YELLOW` | Yellow on, others off |
| `LED OFF` | All off |

The STM32 replies `OK ...` or `ERR ...`. Anything else is rejected. The LLM may also answer `NONE` (request unclear or unrelated), which is never forwarded.

## Setup

### 1. STM32
Flash the firmware in `stm32/` to the Nucleo (USART1 line parser on PA9/PA10, whitelist via `strcmp`, replies `OK`/`ERR`).

You can test it alone from your PC through the ST-LINK serial port (for example `screen /dev/ttyACM0 115200`) before connecting the ESP32.

### 2. ESP32
1. Install the ESP32 board package in Arduino IDE and select **ESP32 Dev Module**.
2. Install the **ArduinoJson 7.x** library (Tools, Manage Libraries).
3. Get a free API key from [Google AI Studio](https://aistudio.google.com/).
4. Copy `secrets.example.h` to `secrets.h` and fill in your values:

   ```cpp
   #define WIFI_SSID "your-wifi-name"
   #define WIFI_PASS "your-wifi-password"
   #define API_KEY   "your-gemini-api-key"
   ```
5. Open `esp32/esp32_step7.ino`, upload it, and open the Serial Monitor at **115200 baud** with line ending set to **Newline**.

The model is set by `MODEL` at the top of the sketch (`gemini-flash-lite-latest`). If you get an HTTP 404, use a current model name from AI Studio.

## Usage

| You type | What happens |
|---|---|
| `LED BLUE` | Sent straight to the STM32 (no Wi-Fi or AI needed) |
| `turn on the blue light` | Gemini, then whitelist, then STM32, if valid |
| `éteins tout` | Same path, expected to become `LED OFF` |
| `what is the weather` | Gemini answers `NONE`, nothing is sent |
| `CMD <sentence>` | Same as a plain sentence |
| `RAW <text>` | Sends text to the STM32 untouched (to test its own whitelist) |
| `IP` | Prints the ESP32 IP address and Wi-Fi signal strength |

Example session:

```
Thinking...
AI raw: [LED BLUE]
VALID -> sent: LED BLUE
STM32: OK
```

### Quick tests
1. `turn on the blue light` lights the blue LED and returns `OK`.
2. `RAW LED PURPLE` returns `ERR` from the STM32, proving it rejects bad input on its own.
3. Turn off your router, then type `LED BLUE`. It still works.

## Project structure (suggested)

```
.
├── README.md
├── .gitignore            # must contain: secrets.h
├── esp32/
│   ├── esp32_step7.ino
│   └── secrets.example.h
└── stm32/                # CubeIDE project or main.c
```

**Never commit `secrets.h`.** Add this line to `.gitignore`:

```
secrets.h
```

## Known limitations

- The AI call blocks the ESP32 loop for up to 20 seconds on a slow or failed request.
- TLS certificate checking is disabled (`setInsecure()`), so the connection is encrypted but the server is not verified. Do not use this as-is for anything sensitive.
- Gemini can occasionally return HTTP 503 (overloaded); the command is then rejected and you can retry.
- The STM32 receives with polling (`HAL_UART_Receive`, 10 ms timeout). Switch to interrupt or DMA if characters drop.
- The ESP32 does not yet warn when the STM32 stops answering.
- French and Arabic depend on the model's behavior; the system prompt requests them but they are not exhaustively tested.

## Ideas for next steps

- Failure handling: run the AI call in a separate FreeRTOS task, add timeouts and retries, verify certificates, detect an unplugged STM32
- Blink and cycle modes handled on the STM32
- Button feedback from the STM32 to the ESP32
- Web page or Telegram bot instead of the Serial Monitor
- Move the AI call to a Linux server and let the ESP32 act as a simple node, as part of a local shop-management system (stock, sales, barcode scanner, customer display)

## Design rules

- The STM32 is the final safety check and whitelists commands.
- The ESP32 validates the AI reply before forwarding anything.
- The AI never controls hardware directly.
- The LLM must reply with exactly one command or `NONE`.
- API keys stay in a separate secrets file.
- Typing a valid command must work without Wi-Fi or the AI.

## License

Add the license of your choice (for example MIT) as a `LICENSE` file and name it here.
