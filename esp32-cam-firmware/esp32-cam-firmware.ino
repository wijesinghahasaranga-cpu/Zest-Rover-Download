/*
 * ZEST ROVER v1.1.0 — ESP32-CAM Firmware (AI-Thinker)
 * Developed by Zest-Labs
 */

#include "esp_camera.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>

// --- Camera Pin Definitions (AI-THINKER) ---
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

// --- Motor Pins (L298N) ---
#define IN1 13
#define IN2 14
#define IN3 15
#define IN4 2

// --- Flash / LED ---
#define FLASH_LED_PIN 4

const char* AP_SSID = "ESP32_Rover";
const char* AP_PASS = "12345678";

WebServer server(80);
WebServer streamServer(81);
Preferences preferences;

int motorSpeed = 120; // Default PWM Speed (20 - 255)

void setupMotors() {
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  
  // LEDC Setup for PWM Speed Control (ESP32 hardware PWM)
  ledcAttach(IN1, 2000, 8);
  ledcAttach(IN2, 2000, 8);
  ledcAttach(IN3, 2000, 8);
  ledcAttach(IN4, 2000, 8);
  stopMotors();
}

void setMotorSpeed(int s) {
  motorSpeed = constrain(s, 20, 255);
}

void stopMotors() {
  ledcWrite(IN1, 0); ledcWrite(IN2, 0);
  ledcWrite(IN3, 0); ledcWrite(IN4, 0);
}

void moveForward() {
  ledcWrite(IN1, motorSpeed); ledcWrite(IN2, 0);
  ledcWrite(IN3, motorSpeed); ledcWrite(IN4, 0);
}

void moveBackward() {
  ledcWrite(IN1, 0); ledcWrite(IN2, motorSpeed);
  ledcWrite(IN3, 0); ledcWrite(IN4, motorSpeed);
}

void turnLeft() {
  ledcWrite(IN1, 0); ledcWrite(IN2, motorSpeed);
  ledcWrite(IN3, motorSpeed); ledcWrite(IN4, 0);
}

void turnRight() {
  ledcWrite(IN1, motorSpeed); ledcWrite(IN2, 0);
  ledcWrite(IN3, 0); ledcWrite(IN4, motorSpeed);
}

// MJPEG Stream Handler on port 81
void handleStream() {
  WiFiClient client = streamServer.client();
  String response = "HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace; boundary=123456789000000000000987654321\r\n\r\n";
  client.print(response);

  while (true) {
    camera_fb_t * fb = esp_camera_fb_get();
    if (!fb) { delay(10); continue; }

    client.printf("--123456789000000000000987654321\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", fb->len);
    client.write(fb->buf, fb->len);
    client.print("\r\n");
    esp_camera_fb_return(fb);
    delay(40); // ~25 FPS
  }
}

void setup() {
  Serial.begin(115200);
  setupMotors();
  pinMode(FLASH_LED_PIN, OUTPUT);

  // Initialize Camera
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_siod = SIOD_GPIO_NUM;
  config.pin_sioc = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size = FRAMESIZE_QVGA;
  config.jpeg_quality = 12;
  config.fb_count = 1;

  esp_camera_init(&config);

  // Read saved Home Wi-Fi
  preferences.begin("rover-wifi", false);
  String ssid = preferences.getString("ssid", "");
  String pass = preferences.getString("pass", "");

  if (ssid != "") {
    WiFi.begin(ssid.c_str(), pass.c_str());
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 15) { delay(500); attempts++; }
  }

  if (WiFi.status() != WL_CONNECTED) {
    WiFi.softAP(AP_SSID, AP_PASS);
  }

  // Endpoints
  server.on("/ping", []() { server.send(200, "text/plain", "pong"); });
  server.on("/forward", []() { moveForward(); server.send(200, "text/plain", "OK"); });
  server.on("/backward", []() { moveBackward(); server.send(200, "text/plain", "OK"); });
  server.on("/left", []() { turnLeft(); server.send(200, "text/plain", "OK"); });
  server.on("/right", []() { turnRight(); server.send(200, "text/plain", "OK"); });
  server.on("/stop", []() { stopMotors(); server.send(200, "text/plain", "OK"); });
  server.on("/speed", []() {
    if (server.hasArg("val")) {
      setMotorSpeed(server.arg("val").toInt());
    }
    server.send(200, "text/plain", "OK");
  });
  server.on("/setwifi", []() {
    if (server.hasArg("ssid") && server.hasArg("pass")) {
      preferences.putString("ssid", server.arg("ssid"));
      preferences.putString("pass", server.arg("pass"));
      server.send(200, "text/plain", "Saved");
      delay(1000); ESP.restart();
    }
  });

  server.begin();
  streamServer.on("/stream", handleStream);
  streamServer.begin();
}

void loop() {
  server.handleClient();
  streamServer.handleClient();
}
