/*
static const uint8_t D0   = 16;
static const uint8_t D1   = 5;
static const uint8_t D2   = 4;
static const uint8_t D3   = 0;
static const uint8_t D4   = 2;
static const uint8_t D5   = 14;
static const uint8_t D6   = 12;
static const uint8_t D7   = 13;
static const uint8_t D8   = 15;
static const uint8_t D9   = 3;
static const uint8_t D10  = 1;
*/

#define Dallas_DS18B20

#include "config.h"
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <Streaming.h>
#include <OneWire.h>
#include <Wire.h>
#include <EEPROM.h>

#include <DallasTemperature.h>
#include <SHT2x.h>
#include <Adafruit_AHTX0.h>

#define R0 2
#define R1 14

#define SLEEP_DELAY_IN_SECONDS  10
#define ONE_WIRE_BUS 4
#define MQTT_MAX_PACKET_SIZE 256

#define EEPROM_SIZE 16
#define EEPROM_ADDR_RESTART_COUNTER 0
#define MAX_WIFI_RECONNECT_ATTEMPTS 10
#define WIFI_RETRY_PER_AP 20
#define WIFI_RETRY_PER_AP_RECONNECT 30

const int AnalogIn = A0;
int readingIn = 0;
const char* mqtt_server = nullptr;

unsigned long previousMillis = 0;
long rssi;
const long interval = 60000;

uint32_t restartCounter = 0;

WiFiClient espClient;
PubSubClient client(espClient);

#ifdef Dallas_DS18B20
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature DS18B20(&oneWire);
#endif

#ifdef Sensirion_SHT21
SHT2x sht;
#endif

#ifdef Adafruit_AHT0
Adafruit_AHTX0 aht;
#endif


// -----------------------------------------
// EEPROM restart counter helpers
// -----------------------------------------
void loadRestartCounter() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(EEPROM_ADDR_RESTART_COUNTER, restartCounter);

  if (restartCounter == 0xFFFFFFFF) {
    restartCounter = 0;
    EEPROM.put(EEPROM_ADDR_RESTART_COUNTER, restartCounter);
    EEPROM.commit();
  }

  Serial.print("Restart counter loaded: ");
  Serial.println(restartCounter);
}

void saveRestartCounter() {
  EEPROM.put(EEPROM_ADDR_RESTART_COUNTER, restartCounter);
  EEPROM.commit();
}

void incrementRestartCounter() {
  restartCounter++;
  saveRestartCounter();

  Serial.print("Restart counter: ");
  Serial.println(restartCounter);
}


// -----------------------------------------
// Force restart with counter update
// -----------------------------------------
void restartDevice(const char* reason) {
  Serial.println(reason);
  incrementRestartCounter();
  delay(200);
  ESP.restart();
}


// -----------------------------------------
// Try WiFi connection with limited attempts
// -----------------------------------------
bool connectToWifiWithLimit(uint8_t retryPerAp) {

  int apCount = sizeof(ap) / sizeof(ap[0]);
  int reconnectAttempts = 0;
  int apIndex = 0;

  WiFi.hostname(hostname);

  while (reconnectAttempts < MAX_WIFI_RECONNECT_ATTEMPTS) {

    Serial.println();
    Serial.print("WiFi forsøg ");
    Serial.print(reconnectAttempts + 1);
    Serial.print(" af ");
    Serial.println(MAX_WIFI_RECONNECT_ATTEMPTS);

    Serial.print("Connecting to ");
    Serial.println(ap[apIndex].ssid);

    WiFi.begin(ap[apIndex].ssid, ap[apIndex].password);

    int retry = 0;
    while (WiFi.status() != WL_CONNECTED && retry < retryPerAp) {
      delay(500);
      Serial.print(".");
      retry++;
      ESP.wdtFeed();
    }

    if (WiFi.status() == WL_CONNECTED) {
      mqtt_server = ap[apIndex].mqtt_server;

      Serial.println("");
      Serial.println("WiFi connected");
      Serial.println(WiFi.localIP());

      rssi = WiFi.RSSI();

      Serial.print("RSSI: ");
      Serial.println(rssi);

      Serial.print("Hostname: ");
      Serial.println(WiFi.hostname());

      return true;
    }

    Serial.println("");
    Serial.println("Forbindelse fejlede.");

    reconnectAttempts++;
    apIndex++;
    if (apIndex >= apCount) {
      apIndex = 0;
    }
  }

  return false;
}


// -----------------------------------------
// SETUP
// -----------------------------------------
void setup() {

  Serial.begin(115200);

  loadRestartCounter();

  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);

#ifdef Dallas_DS18B20
  DS18B20.begin();
#endif

  pinMode(R0, OUTPUT);
  pinMode(R1, OUTPUT);

  digitalWrite(R0, LOW);
  digitalWrite(R1, LOW);

#ifdef Sensirion_SHT21
  Wire.begin(D2, D1);
#endif

#ifdef Adafruit_AHT0
  Wire.begin(D2, D1);

  if (!aht.begin()) {
    Serial.println("Kunne ikke finde AHT20 sensor!");
    while (1) delay(10);
  }

  Serial.println("AHT20 sensor fundet");
#endif

  ESP.wdtEnable(10000);

  if (!connectToWifiWithLimit(WIFI_RETRY_PER_AP)) {
    restartDevice("WiFi kunne ikke forbindes ved opstart. Genstarter...");
  }

  client.setServer(mqtt_server, 1883);
  client.setKeepAlive(30);
  client.setSocketTimeout(10);
  client.setCallback(callback);
}


// -----------------------------------------
// MQTT Callback
// -----------------------------------------
void callback(char* topic, byte* payload, unsigned int length) {

  char message_buff[100];
  int x = 0;

  Serial.print("Message arrived [");
  Serial.print(topic);
  Serial.print("] ");

  for (unsigned int i = 0; i < length && i < sizeof(message_buff) - 1; i++) {
    message_buff[i] = payload[i];
    x++;
  }

  message_buff[x] = '\0';

  String msgString = String(message_buff);

  Serial.println("Payload: " + msgString);

  switch (msgString[0]) {

    case '0':
      if (msgString[2] == '1') {
        digitalWrite(R0, HIGH);
        digitalWrite(R1, HIGH);
      } else {
        digitalWrite(R0, LOW);
        digitalWrite(R1, LOW);
      }
      break;

    case '1':
      if (msgString[2] == '1') {
        digitalWrite(R0, HIGH);
      } else {
        digitalWrite(R0, LOW);
      }
      break;

    case '2':
      if (msgString[2] == '1') {
        digitalWrite(R1, HIGH);
      } else {
        digitalWrite(R1, LOW);
      }
      break;
  }

  send_messure_data();
}


// -----------------------------------------
// Send data
// -----------------------------------------
void send_messure_data() {

#ifdef Dallas_DS18B20
  float temperature;

  do {
    DS18B20.requestTemperatures();
    temperature = DS18B20.getTempCByIndex(0);
    delay(100);
  } while (temperature == 85.0 || temperature == (-127.0));
#endif

  readingIn = analogRead(AnalogIn);
  rssi = WiFi.RSSI();

  String json =
    "{"
    "\"temperature\": " + String(temperature) + ","
    "\"rssi\": " + String(rssi) + ","
    "\"analog\": " + String(readingIn) + ","
    "\"restart_counter\": " + String(restartCounter) + ","
    "\"relay_1\": " + String(digitalRead(R0)) + ","
    "\"relay_2\": " + String(digitalRead(R1)) +
    "}";

  char jsonChar[220];
  json.toCharArray(jsonChar, sizeof(jsonChar));

  if (client.publish(mqtt_topic, jsonChar)) {
    Serial.println(json);
  } else {
    Serial.println("Ikke sendt (MQTT-fejl)");
  }
}


// -----------------------------------------
// MQTT reconnect
// -----------------------------------------
void reconnect() {

  while (!client.connected()) {

    Serial.print("Attempting MQTT connection...");

    if (client.connect(mqtt_id, mqtt_username, mqtt_password)) {

      Serial.println("connected");

      client.subscribe(mqtt_subscribe);
      send_messure_data();

    } else {

      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" prøver igen om 5 sek.");

      ESP.wdtFeed();
      delay(5000);
    }
  }
}


// -----------------------------------------
// WiFi check
// -----------------------------------------
void check_wifi_connection() {

  if (WiFi.status() == WL_CONNECTED) return;

  Serial.println("WiFi mistet! Forsøger reconnect...");

  WiFi.disconnect();
  delay(100);

  if (connectToWifiWithLimit(WIFI_RETRY_PER_AP_RECONNECT)) {
    client.setServer(mqtt_server, 1883);

    Serial.println("WiFi genoprettet!");
    Serial.println(WiFi.localIP());

    rssi = WiFi.RSSI();
    return;
  }

  restartDevice("Maks. antal WiFi reconnect-forsøg nået. Genstarter...");
}


// -----------------------------------------
// LOOP
// -----------------------------------------
void loop() {

  unsigned long currentMillis = millis();

  check_wifi_connection();

  if (WiFi.status() == WL_CONNECTED) {

    if (!client.connected()) {
      ESP.wdtDisable();
      reconnect();
      ESP.wdtEnable(10000);
    }

    client.loop();

  } else {

    Serial.println("Ingen WiFi - venter...");
    delay(2000);
  }

  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;

    if (client.connected()) {
      send_messure_data();
    }
  }

  ESP.wdtFeed();
}