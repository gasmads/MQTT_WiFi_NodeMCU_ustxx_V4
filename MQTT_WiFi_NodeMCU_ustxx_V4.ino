// --------------------------------------------------
// ESP32-C3 SuperMini
// MQTT + 2 relæer + OLED SSD1306 + PT1000/MAX31865
//
// --------------------------------------------------

static const uint8_t D0   = 0;
static const uint8_t D1   = 1;
static const uint8_t D2   = 2;
static const uint8_t D3   = 3;
static const uint8_t D4   = 4;
static const uint8_t D5   = 5;
static const uint8_t D6   = 6;
static const uint8_t D7   = 7;
static const uint8_t D8   = 8;
static const uint8_t D9   = 9;
static const uint8_t D10  = 10;
static const uint8_t D20  = 20;
static const uint8_t D21  = 21;

// --------------------------------------------------
// Features
// --------------------------------------------------
//#define DS18B20
#define PT1000
#define USE_ANALOG_INPUT false

#include "config.h"
#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <esp_task_wdt.h>
#include <esp_arduino_version.h>

#ifdef DS18B20
#include <OneWire.h>
#include <DallasTemperature.h>
#endif

#ifdef PT1000
#include <Adafruit_MAX31865.h>
#endif

// --------------------------------------------------
// Pins
// --------------------------------------------------
#define R0 D0
#define R1 D1

#define OLED_SDA D6
#define OLED_SCL D7
#define OLED_ADDR 0x3C

#define EEPROM_SDA D5
#define EEPROM_SCL D4

#define ONE_WIRE_BUS D9

#define MAX31865_CLK D10
#define MAX31865_SDO D9
#define MAX31865_SDI D8
#define MAX31865_CS  D3

const int AnalogIn = D2;

// --------------------------------------------------
// OLED
// --------------------------------------------------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// --------------------------------------------------
// DS18B20
// --------------------------------------------------
#ifdef DS18B20
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature ds18b20(&oneWire);
float ds18b20Temperature = -127.0;
#endif

// --------------------------------------------------
// PT1000 / MAX31865
// --------------------------------------------------
#ifdef PT1000
Adafruit_MAX31865 max31865 = Adafruit_MAX31865(
  MAX31865_CS,
  MAX31865_SDI,
  MAX31865_SDO,
  MAX31865_CLK
);

float pt1000Temperature = -999.0;
#endif

// --------------------------------------------------
// Globals
// --------------------------------------------------
const char* mqtt_server = nullptr;

unsigned long previousMillis = 0;
#ifdef PT1000
const long interval = 5000;
#else
const long interval = 60000;
#endif

long rssi = 0;
int readingIn = 0;

WiFiClient espClient;
PubSubClient client(espClient);

// --------------------------------------------------
// Temperaturer
// --------------------------------------------------
#ifdef DS18B20
void readDS18B20() {
  ds18b20.requestTemperatures();
  float t = ds18b20.getTempCByIndex(0);

  if (t != DEVICE_DISCONNECTED_C && t != 85.0) {
    ds18b20Temperature = t;
  }
}
#endif

#ifdef PT1000
void readPT1000() {
  pt1000Temperature = max31865.temperature(1000.0, 4300.0);
}
#endif

// --------------------------------------------------
// OLED netværksinfo
// --------------------------------------------------
void oledNetworkInfo() {

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(0, 0);
  display.print("Host:");
  display.println(WiFi.getHostname());

  display.print("IP:");
  display.println(WiFi.localIP());

  display.print("GW:");
  display.println(WiFi.gatewayIP());

  display.print("SSID:");
  display.println(WiFi.SSID());

  display.display();
}

// --------------------------------------------------
// OLED status
// --------------------------------------------------
void oledStatus() {

  rssi = WiFi.RSSI();

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(0, 0);
  display.print("IP:");
  display.println(WiFi.localIP());

  display.setCursor(0, 16);
  display.print("R0:");
  display.println(digitalRead(R0) ? "ON" : "OFF");

  display.setCursor(0, 28);
  display.print("R1:");
  display.println(digitalRead(R1) ? "ON" : "OFF");

#ifdef DS18B20
  display.setCursor(0, 40);
  display.print("DS:");
  display.print(ds18b20Temperature, 1);
  display.print(" C");
#endif

#ifdef PT1000
  display.setCursor(0, 40);
  display.print("PT:");
  display.print(pt1000Temperature, 1);
  display.print(" C");
#endif

  display.setCursor(76, 56);
  display.print("RSSI:");
  display.print(rssi);

  display.display();
}

// --------------------------------------------------
// Send data
// --------------------------------------------------
void send_messure_data() {

#if USE_ANALOG_INPUT
  readingIn = analogRead(AnalogIn);
#else
  readingIn = -1;
#endif

#ifdef DS18B20
  readDS18B20();
#endif

#ifdef PT1000
  readPT1000();
#endif

  rssi = WiFi.RSSI();

  String json = "{";
  json.reserve(200);

  json += "\"rssi\":" + String(rssi) + ",";

#if USE_ANALOG_INPUT
  json += "\"analog\":" + String(readingIn) + ",";
#endif

#ifdef DS18B20
  json += "\"ds18b20\":" + String(ds18b20Temperature, 2) + ",";
#endif

#ifdef PT1000
  json += "\"pt1000\":" + String(pt1000Temperature, 2) + ",";
#endif

  json += "\"relay_1\":" + String(digitalRead(R0)) + ",";
  json += "\"relay_2\":" + String(digitalRead(R1));
  json += "}";

  char payload[240];
  json.toCharArray(payload, sizeof(payload));

  if (client.publish(mqtt_topic, payload)) {
    Serial.println(json);
  } else {
    Serial.println("MQTT fejl");
  }

  oledStatus();
}

// --------------------------------------------------
// MQTT callback
// --------------------------------------------------
void callback(char* topic, byte* payload, unsigned int length) {

  char msg[100];

  if (length >= sizeof(msg))
    length = sizeof(msg) - 1;

  memcpy(msg, payload, length);
  msg[length] = 0;

  String command = String(msg);

  Serial.print("MQTT: ");
  Serial.println(command);

  if (command.length() < 3) return;

  switch (command[0]) {

    case '0':
      digitalWrite(R0, command[2] == '1');
      digitalWrite(R1, command[2] == '1');
      break;

    case '1':
      digitalWrite(R0, command[2] == '1');
      break;

    case '2':
      digitalWrite(R1, command[2] == '1');
      break;
  }

  oledStatus();
  send_messure_data();
}

// --------------------------------------------------
// WiFi
// --------------------------------------------------
void setup_wifi() {

  delay(100);
  WiFi.setHostname(hostname);

  for (int i = 0; i < (sizeof(ap) / sizeof(ap[0])); i++) {

    Serial.print("Forbinder til ");
    Serial.println(ap[i].ssid);

    WiFi.begin(ap[i].ssid, ap[i].password);
    WiFi.setTxPower(WIFI_POWER_15dBm);

    int retry = 0;

    while (WiFi.status() != WL_CONNECTED && retry < 20) {
      delay(500);
      Serial.print(".");
      retry++;
    }

    if (WiFi.status() == WL_CONNECTED) {
      mqtt_server = ap[i].mqtt_server;
      break;
    }
  }

  Serial.println();
  Serial.println("WiFi connected");
  Serial.println(WiFi.localIP());
}

// --------------------------------------------------
// MQTT reconnect
// --------------------------------------------------
void reconnect() {

  while (!client.connected()) {

    Serial.print("MQTT forbinder... ");

    if (client.connect(mqtt_id, mqtt_username, mqtt_password)) {

      Serial.println("OK");
      client.subscribe(mqtt_subscribe);
      send_messure_data();

    } else {

      Serial.print("Fejl:");
      Serial.println(client.state());
      delay(5000);
    }
  }
}

// --------------------------------------------------
// Setup
// --------------------------------------------------
void setup() {

  Serial.begin(115200);

  pinMode(R0, OUTPUT);
  pinMode(R1, OUTPUT);

  digitalWrite(R0, LOW);
  digitalWrite(R1, LOW);

#ifdef DS18B20
  ds18b20.begin();
#endif

#ifdef PT1000
  max31865.begin(MAX31865_2WIRE);
#endif

  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setClock(100000);

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("OLED ikke fundet");
  }

  display.clearDisplay();
  display.display();

  setup_wifi();

#ifdef DS18B20
  readDS18B20();
#endif

#ifdef PT1000
  readPT1000();
#endif

  oledNetworkInfo();
  delay(4000);
  oledStatus();

  client.setServer(mqtt_server, 1883);
  client.setCallback(callback);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t cfg = {
    .timeout_ms = 10000,
    .idle_core_mask = 0,
    .trigger_panic = true
  };
  esp_task_wdt_init(&cfg);
#else
  esp_task_wdt_init(10, true);
#endif

  esp_task_wdt_add(NULL);
}

// --------------------------------------------------
// Loop
// --------------------------------------------------
void loop() {

  if (!client.connected())
    reconnect();

  client.loop();

  unsigned long now = millis();

  if (now - previousMillis >= interval) {
    previousMillis = now;
    send_messure_data();
  }

  esp_task_wdt_reset();
}