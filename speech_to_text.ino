#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "driver/i2s.h"

// ====== WIFI ======
const char* ssid = "Arfaoui’s iPhone";
const char* password = "wifieya2025";

// ====== ELEVENLABS ======
const char* api_key = "sk_c33b1702308c95a37c31c2cfd93b3f2b4d36ff0f6075095e";
const char* stt_url = "https://api.elevenlabs.io/v1/speech-to-text";

// ====== I2S MICRO ======
#define I2S_WS 15
#define I2S_SD 32
#define I2S_SCK 14

#define SAMPLE_RATE 16000
#define SAMPLE_BITS 16
#define WAV_HEADER_SIZE 44

// Buffer RAM normal (28 KB max pour ESP32)
#define AUDIO_BUFFER_SIZE 28000
uint8_t audio_buffer[AUDIO_BUFFER_SIZE];
size_t audio_size = 0;

// ============================================================
// WAV HEADER
// ============================================================
void generate_wav_header(uint8_t* header, uint32_t data_size, uint32_t sample_rate) {
  uint32_t file_size = data_size + 36;
  uint32_t byte_rate = sample_rate * 2;

  uint8_t h[44] = {
    'R','I','F','F',
    file_size, file_size>>8, file_size>>16, file_size>>24,
    'W','A','V','E',
    'f','m','t',' ',
    16,0,0,0,
    1,0,
    1,0,
    sample_rate, sample_rate>>8, sample_rate>>16, sample_rate>>24,
    byte_rate, byte_rate>>8, byte_rate>>16, byte_rate>>24,
    2,0,
    16,0,
    'd','a','t','a',
    data_size, data_size>>8, data_size>>16, data_size>>24
  };

  memcpy(header, h, 44);
}

// ============================================================
// I2S INIT
// ============================================================
void initI2S() {
  i2s_config_t cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 4,
    .dma_buf_len = 512,
    .use_apll = false,
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };

  i2s_pin_config_t pins = {
    .bck_io_num = I2S_SCK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_SD
  };

  i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pins);
  i2s_zero_dma_buffer(I2S_NUM_0);
}

// ============================================================
// WIFI INIT
// ============================================================
void connectWiFi() {
  WiFi.begin(ssid, password);
  Serial.print("Connecting");

  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
  }

  Serial.println("\nConnected!");
}

// ============================================================
// RECORDING
// ============================================================
void recordAudio() {
  Serial.println("🎤 Recording 5 seconds...");

  uint8_t temp[1024];
  audio_size = WAV_HEADER_SIZE;
  unsigned long start = millis();

  while (millis() - start < 5000) {
    size_t readBytes = 0;
    i2s_read(I2S_NUM_0, temp, sizeof(temp), &readBytes, portMAX_DELAY);

    if (audio_size + readBytes < AUDIO_BUFFER_SIZE) {
      memcpy(audio_buffer + audio_size, temp, readBytes);
      audio_size += readBytes;
    }
  }

  generate_wav_header(audio_buffer, audio_size - WAV_HEADER_SIZE, SAMPLE_RATE);

  Serial.printf("Audio captured: %d bytes\n", audio_size);
}

// ============================================================
// SEND TO ELEVENLABS
// ============================================================
String sendToElevenLabs() {
  HTTPClient http;
  http.begin(stt_url);

  http.addHeader("xi-api-key", api_key);

  String boundary = "----ESP32BOUNDARY";
  String head = "--" + boundary + "\r\n"
                "Content-Disposition: form-data; name=\"model_id\"\r\n\r\n"
                "scribe_v1\r\n"
                "--" + boundary + "\r\n"
                "Content-Disposition: form-data; name=\"file\"; filename=\"audio.wav\"\r\n"
                "Content-Type: audio/wav\r\n\r\n";

  String tail = "\r\n--" + boundary + "--\r\n";

  int total = head.length() + audio_size + tail.length();

  uint8_t* postData = (uint8_t*)malloc(total);
  memcpy(postData, head.c_str(), head.length());
  memcpy(postData + head.length(), audio_buffer, audio_size);
  memcpy(postData + head.length() + audio_size, tail.c_str(), tail.length());

  http.addHeader("Content-Type", "multipart/form-data; boundary=" + boundary);
  int code = http.POST(postData, total);

  free(postData);

  String resp = http.getString();
  http.end();

  Serial.println(resp);

  DynamicJsonDocument doc(2000);
  deserializeJson(doc, resp);

  return doc["text"] | "";
}

// ============================================================
// SETUP
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(1000);

  initI2S();
  connectWiFi();

  Serial.println("Ready!");
}

// ============================================================
// LOOP
// ============================================================
void loop() {
  recordAudio();
  String txt = sendToElevenLabs();

  Serial.println("\n===== RESULT =====");
  Serial.println(txt);
  Serial.println("=================\n");

  delay(3000);
}
