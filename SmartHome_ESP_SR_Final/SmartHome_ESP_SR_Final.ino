/*
 * ============================================================================
 * ESP32-S3 Offline Voice-Controlled Smart Home (ESP_SR Improved Final)
 * ============================================================================
 * Target Board : ESP32-S3 N16R8 (Flash: 16MB, PSRAM: OPI PSRAM)
 * Microphone   : INMP441 I2S (SCK=12, WS=13, SD=14, L/R=GND, VDD=3.3V)
 * Display      : 16x2 I2C LCD at 0x27 (SDA=8, SCL=9, VCC=5V)
 * RGB LEDs     : 8x T1S2812B-8 (DIN=16 via 330R resistor, VCC=External 5V)
 * Fan Driver   : HW-532 N-Channel MOSFET (TRIG=17, External 5V + 1N4007 diode)
 *
 * Improvements over previous ESP_SR sketch:
 *  1. Distinct, easier-to-recognize command phrases mapped to the 6 modes
 *  2. Live 16x2 LCD feedback on Wake Word ("SPEAK COMMAND...") & Timeout
 *  3. Dual-core safe synchronization (portMUX_TYPE) between callback & loop()
 *  4. Serial Monitor manual test commands (STUDY, MOVIE, NIGHT, NORMAL, SLEEP, OFF)
 * ============================================================================
 */

#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_NeoPixel.h>
#include "ESP_I2S.h"
#include "ESP_SR.h"

// =================================================
// PIN CONFIGURATION
// =================================================
#define I2S_BCLK       12
#define I2S_WS         13
#define I2S_DIN        14

#define RGB_PIN        16
#define RGB_COUNT      8

#define FAN_PIN        17

#define LCD_SDA        8
#define LCD_SCL        9
#define LCD_ADDRESS    0x27

// =================================================
// HARDWARE OBJECTS
// =================================================
I2SClass i2s;
Adafruit_NeoPixel pixels(RGB_COUNT, RGB_PIN, NEO_GRB + NEO_KHZ800);
LiquidCrystal_I2C lcd(LCD_ADDRESS, 16, 2);

// =================================================
// COMMAND IDs (MUST START FROM 1)
// =================================================
enum {
  CMD_STUDY = 1,
  CMD_MOVIE,
  CMD_NIGHT,
  CMD_NORMAL,
  CMD_SLEEP,
  CMD_OFF
};

// =================================================
// OFFLINE VOICE COMMANDS (Distinct phrases improve MultiNet accuracy)
// =================================================
static const sr_cmd_t commands[] = {
  {CMD_STUDY,  "study time"},
  {CMD_STUDY,  "study light"},
  {CMD_STUDY,  "reading mode"},
  {CMD_STUDY,  "study mode"},
  {CMD_MOVIE,  "watch movie"},
  {CMD_MOVIE,  "movie mode"},
  {CMD_NIGHT,  "night light"},
  {CMD_NIGHT,  "night mode"},
  {CMD_NORMAL, "normal light"},
  {CMD_NORMAL, "normal mode"},
  {CMD_SLEEP,  "go to sleep"},
  {CMD_SLEEP,  "sleep mode"},
  {CMD_OFF,    "turn off"},
  {CMD_OFF,    "turn everything off"}
};

// =================================================
// THREAD-SAFE SHARED STATE
// =================================================
enum UiState {
  UI_NONE = 0,
  UI_WAKEWORD,
  UI_TIMEOUT,
  UI_APPLY_MODE
};

static portMUX_TYPE srMux = portMUX_INITIALIZER_UNLOCKED;
static volatile int pendingMode = -1;
static volatile int pendingUiState = UI_NONE;

static const char* activeModeLabel = "NORMAL";
static bool ledsActive = false;
static uint8_t fanSpeed = 0;

// =================================================
// LCD CONTROL
// =================================================
void showLcd(const char* line1, const char* line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print(line2);
}

void showActiveStatusOnLcd() {
  char l1[17];
  char l2[17];
  snprintf(l1, sizeof(l1), "MODE: %s", activeModeLabel);
  snprintf(l2, sizeof(l2), "L:%s F:%s HI ESP", ledsActive ? "ON" : "OFF", (fanSpeed > 0) ? "ON" : "OFF");
  showLcd(l1, l2);
}

// =================================================
// RGB & FAN CONTROL
// =================================================
void setRGB(uint8_t red, uint8_t green, uint8_t blue, uint8_t brightness) {
  pixels.setBrightness(brightness);
  pixels.fill(pixels.Color(red, green, blue));
  pixels.show();
  ledsActive = (brightness > 0) && (red > 0 || green > 0 || blue > 0);
}

void setFan(uint8_t speed) {
  fanSpeed = speed;
  analogWrite(FAN_PIN, speed);
}

// =================================================
// APPLY SELECTED MODE
// =================================================
void applyMode(int mode) {
  switch (mode) {
    case CMD_STUDY:
      activeModeLabel = "STUDY";
      setRGB(220, 240, 255, 255);
      setFan(255);
      showActiveStatusOnLcd();
      Serial.println("[MODE] STUDY MODE ACTIVATED");
      break;

    case CMD_MOVIE:
      activeModeLabel = "MOVIE";
      setRGB(70, 0, 180, 90);
      setFan(255);
      showActiveStatusOnLcd();
      Serial.println("[MODE] MOVIE MODE ACTIVATED");
      break;

    case CMD_NIGHT:
      activeModeLabel = "NIGHT";
      setRGB(255, 90, 10, 45);
      setFan(0);
      showActiveStatusOnLcd();
      Serial.println("[MODE] NIGHT MODE ACTIVATED");
      break;

    case CMD_NORMAL:
      activeModeLabel = "NORMAL";
      setRGB(255, 220, 170, 180);
      setFan(255);
      showActiveStatusOnLcd();
      Serial.println("[MODE] NORMAL MODE ACTIVATED");
      break;

    case CMD_SLEEP:
      activeModeLabel = "SLEEP";
      setRGB(180, 20, 5, 20);
      setFan(0);
      showActiveStatusOnLcd();
      Serial.println("[MODE] SLEEP MODE ACTIVATED");
      break;

    case CMD_OFF:
      activeModeLabel = "OFF";
      setRGB(0, 0, 0, 0);
      setFan(0);
      showActiveStatusOnLcd();
      Serial.println("[MODE] ALL DEVICES OFF");
      break;

    default:
      Serial.println("[WARN] INVALID COMMAND ID");
      break;
  }
}

// =================================================
// ESP-SR EVENT HANDLER (Keep fast, no LCD calls here)
// =================================================
void onSrEvent(sr_event_t event, int command_id, int phrase_id) {
  Serial.printf("SR EVENT: %d | COMMAND: %d | PHRASE: %d\n", (int)event, command_id, phrase_id);

  switch (event) {
    case SR_EVENT_WAKEWORD:
    case SR_EVENT_WAKEWORD_CHANNEL:
      Serial.println("WAKE WORD DETECTED: HI ESP -> SPEAK COMMAND");
      portENTER_CRITICAL(&srMux);
      pendingUiState = UI_WAKEWORD;
      portEXIT_CRITICAL(&srMux);
      ESP_SR.setMode(SR_MODE_COMMAND);
      break;

    case SR_EVENT_COMMAND:
      Serial.printf("COMMAND RECOGNIZED: %d\n", command_id);
      if (command_id >= CMD_STUDY && command_id <= CMD_OFF) {
        portENTER_CRITICAL(&srMux);
        pendingMode = command_id;
        pendingUiState = UI_APPLY_MODE;
        portEXIT_CRITICAL(&srMux);
      }
      ESP_SR.setMode(SR_MODE_WAKEWORD);
      Serial.println("READY FOR NEXT HI ESP");
      break;

    case SR_EVENT_TIMEOUT:
      Serial.println("COMMAND TIMEOUT -> LISTENING FOR HI ESP");
      portENTER_CRITICAL(&srMux);
      pendingUiState = UI_TIMEOUT;
      portEXIT_CRITICAL(&srMux);
      ESP_SR.setMode(SR_MODE_WAKEWORD);
      break;

    default:
      break;
  }
}

// =================================================
// SERIAL MANUAL TEST OVERRIDE
// =================================================
void checkSerialCommands() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  cmd.toUpperCase();
  if (cmd == "STUDY")       applyMode(CMD_STUDY);
  else if (cmd == "MOVIE")  applyMode(CMD_MOVIE);
  else if (cmd == "NIGHT")  applyMode(CMD_NIGHT);
  else if (cmd == "NORMAL") applyMode(CMD_NORMAL);
  else if (cmd == "SLEEP")  applyMode(CMD_SLEEP);
  else if (cmd == "OFF")    applyMode(CMD_OFF);
}

// =================================================
// SETUP
// =================================================
void setup() {
  Serial.begin(115200);
  delay(1500);

  Serial.println("\n================================");
  Serial.println("ESP32-S3 HOME AUTOMATION (ESP_SR)");
  Serial.println("================================");

  pinMode(FAN_PIN, OUTPUT);
  analogWrite(FAN_PIN, 0);

  pixels.begin();
  pixels.setBrightness(100);
  pixels.clear();
  pixels.show();

  Wire.begin(LCD_SDA, LCD_SCL);
  Wire.setTimeOut(1000);
  lcd.init();
  lcd.backlight();
  showLcd("HOME AUTOMATION", "STARTING...");

  if (!psramFound()) {
    Serial.println("ERROR: PSRAM NOT FOUND (Enable OPI PSRAM)");
    showLcd("PSRAM ERROR", "ENABLE OPI PSRAM");
    while (true) delay(1000);
  }
  Serial.printf("PSRAM SIZE: %u BYTES\n", (unsigned int)ESP.getPsramSize());

  i2s.setPins(I2S_BCLK, I2S_WS, -1, I2S_DIN);
  i2s.setTimeout(1000);

  if (!i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) {
    Serial.println("ERROR: I2S BEGIN FAILED");
    showLcd("MIC ERROR", "CHECK I2S PINS");
    while (true) delay(1000);
  }

  if (!i2s.configureRX(16000, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO, I2S_RX_TRANSFORM_32_TO_16, I2S_STD_SLOT_LEFT)) {
    Serial.println("ERROR: MICROPHONE RX FAILED");
    showLcd("MIC RX ERROR", "CHECK INMP441");
    while (true) delay(1000);
  }

  ESP_SR.onEvent(onSrEvent);

  bool started = ESP_SR.begin(
    i2s,
    commands,
    sizeof(commands) / sizeof(commands[0]),
    SR_CHANNELS_MONO,
    SR_MODE_WAKEWORD,
    "M"
  );

  if (!started) {
    Serial.println("ERROR: ESP-SR FAILED");
    showLcd("VOICE ERROR", "ESP-SR FAILED");
    while (true) delay(1000);
  }

  Serial.println("ESP-SR READY. Say 'HI ESP' then a command:");
  Serial.println("  study time / study light / reading mode / study mode");
  Serial.println("  watch movie / movie mode");
  Serial.println("  night light / night mode");
  Serial.println("  normal light / normal mode");
  Serial.println("  go to sleep / sleep mode");
  Serial.println("  turn off / turn everything off");

  showLcd("HOME AUTOMATION", "SAY HI ESP");
}

// =================================================
// MAIN LOOP
// =================================================
void loop() {
  checkSerialCommands();

  int mode = -1;
  int uiState = UI_NONE;

  portENTER_CRITICAL(&srMux);
  mode = pendingMode;
  pendingMode = -1;
  uiState = pendingUiState;
  pendingUiState = UI_NONE;
  portEXIT_CRITICAL(&srMux);

  if (uiState == UI_WAKEWORD) {
    showLcd("HI ESP HEARD!", "SPEAK COMMAND...");
  } else if (uiState == UI_TIMEOUT) {
    showActiveStatusOnLcd();
  }

  if (mode >= CMD_STUDY && mode <= CMD_OFF) {
    applyMode(mode);
  }

  delay(20);
}
