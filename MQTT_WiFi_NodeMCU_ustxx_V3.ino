// --------------------------------------------------
// NodeMCU pin reference
// --------------------------------------------------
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

//#define Dallas_DS18B20
//#define Sensirion_SHT21
//#define Adafruit_AHT0

#include "config.h"
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <EEPROM.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <SHT2x.h>
#include <Adafruit_AHTX0.h>

// --------------------------------------------------
// Pins / constants
// --------------------------------------------------
#define R0 2
#define R1 14

#define ONE_WIRE_BUS 4
#define MQTT_PORT 1883

#define EEPROM_SIZE 16
#define EEPROM_ADDR_RESTART_COUNTER 0

#define FORCE_RESET_RESTART_COUNTER false

#define MAX_WIFI_RECONNECT_ATTEMPTS 10
#define WIFI_RETRY_PER_AP 20
#define WIFI_RETRY_PER_AP_RECONNECT 30

#define WIFI_SETTLE_DELAY_MS 2000
#define MQTT_RETRY_DELAY_MS 5000
#define WIFI_RETRY_DELAY_MS 500
#define STATUS_INTERVAL_MS 60000

const int AnalogIn = A0;

// --------------------------------------------------
// Globals
// --------------------------------------------------
const char* mqtt_server = nullptr;

unsigned long previousStatusMillis = 0;
unsigned long lastMqttReconnectAttempt = 0;

long rssi = 0;
int readingIn = 0;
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

// --------------------------------------------------
// Forward declarations
// --------------------------------------------------
void callback(char* topic, byte* payload, unsigned int length);
bool connectToWifiWithLimit(uint8_t retryPerAp);
bool testBrokerTcp();
bool connectMqtt();
void check_wifi_connection();
void send_measure_data();
void restartDevice(const char* reason);
void loadRestartCounter();
void saveRestartCounter();
void incrementRestartCounter();

// --------------------------------------------------
// EEPROM helpers
// --------------------------------------------------
void loadRestartCounter() {
  EEPROM.begin(EEPROM_SIZE);

  if (FORCE_RESET_RESTART_COUNTER) {
    restartCounter = 0;
    EEPROM.put(EEPROM_ADDR_RESTART_COUNTER, restartCounter);
    EEPROM.commit();

    Serial.println("Restart counter manuelt reset via define");
    Serial.print("Restart counter loaded: ");
    Serial.println(restartCounter);
    return;
  }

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

// --------------------------------------------------
// Restart helper
// --------------------------------------------------
void restartDevice(const char* reason) {
  Serial.println(reason);
  incrementRestartCounter();
  delay(200);
  ESP.restart();
}

// --------------------------------------------------
// TCP test to MQTT broker
// --------------------------------------------------
bool testBrokerTcp() {
  if (mqtt_server == nullptr) {
    Serial.println("MQTT server er nullptr");
    return false;
  }

  WiFiClient testClient;

  Serial.print("Tester TCP til ");
  Serial.print(mqtt_server);
  Serial.print(":");
  Serial.println(MQTT_PORT);

  bool ok = testClient.connect(mqtt_server, MQTT_PORT);

  if (ok) {
    Serial.println("TCP OK");
    testClient.stop();
    return true;
  }

  Serial.println("TCP FEJL");
  return false;
}

// --------------------------------------------------
// WiFi and DHCP release
// --------------------------------------------------
void resetWifiRadio() {
  Serial.println("Resetter WiFi radio...");

  WiFi.disconnect(true);
  delay(200);

  WiFi.mode(WIFI_OFF);
  delay(1000);

  WiFi.mode(WIFI_STA);
  delay(200);

  WiFi.hostname(hostname);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);
}

// --------------------------------------------------
// WiFi connect with retries
// --------------------------------------------------
bool connectToWifiWithLimit(uint8_t retryPerAp) {
  const int apCount = sizeof(ap) / sizeof(ap[0]);
  int reconnectAttempts = 0;
  int apIndex = 0;

  WiFi.persistent(true);
  WiFi.setAutoReconnect(true);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.mode(WIFI_STA);
  WiFi.hostname(hostname);

  while (reconnectAttempts < MAX_WIFI_RECONNECT_ATTEMPTS) {
    Serial.println();
    Serial.print("WiFi forsøg ");
    Serial.print(reconnectAttempts + 1);
    Serial.print(" af ");
    Serial.println(MAX_WIFI_RECONNECT_ATTEMPTS);

    Serial.print("Connecting to ");
    Serial.println(ap[apIndex].ssid);

    WiFi.disconnect(true);
    delay(500);

    WiFi.mode(WIFI_STA);
    WiFi.hostname(hostname);
    resetWifiRadio();
    WiFi.begin(ap[apIndex].ssid, ap[apIndex].password);

    int retry = 0;
    while (WiFi.status() != WL_CONNECTED && retry < retryPerAp) {
      delay(WIFI_RETRY_DELAY_MS);
      Serial.print(".");
      retry++;
      yield();
    }

    if (WiFi.status() == WL_CONNECTED) {
      mqtt_server = ap[apIndex].mqtt_server;

      Serial.println();
      Serial.println("WiFi connected");
      Serial.print("IP: ");
      Serial.println(WiFi.localIP());
      Serial.print("Gateway: ");
      Serial.println(WiFi.gatewayIP());
      Serial.print("Subnet: ");
      Serial.println(WiFi.subnetMask());
      Serial.print("DNS: ");
      Serial.println(WiFi.dnsIP());
      Serial.print("RSSI: ");
      Serial.println(WiFi.RSSI());
      Serial.print("Hostname: ");
      Serial.println(WiFi.hostname());
      Serial.print("MQTT server: ");
      Serial.println(mqtt_server);

      delay(WIFI_SETTLE_DELAY_MS);

      if (testBrokerTcp()) {
        rssi = WiFi.RSSI();
        return true;
      }

      Serial.println("WiFi forbundet, men broker kan ikke nås endnu.");
    } else {
      Serial.println();
      Serial.println("WiFi forbindelse fejlede.");
    }

    reconnectAttempts++;
    apIndex++;
    if (apIndex >= apCount) {
      apIndex = 0;
    }
  }

  return false;
}

// --------------------------------------------------
// MQTT connect
// --------------------------------------------------
bool connectMqtt() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("MQTT connect sprunget over: WiFi ikke forbundet");
    return false;
  }

  if (mqtt_server == nullptr) {
    Serial.println("MQTT connect sprunget over: mqtt_server ikke sat");
    return false;
  }

  client.setServer(mqtt_server, MQTT_PORT);

  Serial.print("Attempting MQTT connection...");
  Serial.print(" server=");
  Serial.print(mqtt_server);
  Serial.print(" clientId=");
  Serial.println(mqtt_id);

  if (!testBrokerTcp()) {
    Serial.println("MQTT connect sprunget over: TCP til broker fejler");
    return false;
  }

  if (client.connect(mqtt_id, mqtt_username, mqtt_password)) {
    Serial.println("MQTT connected");

    if (client.subscribe(mqtt_subscribe)) {
      Serial.print("Subscribed to: ");
      Serial.println(mqtt_subscribe);
    } else {
      Serial.print("Subscribe fejlede: ");
      Serial.println(mqtt_subscribe);
    }

    send_measure_data();
    return true;
  }

  Serial.print("MQTT failed, rc=");
  Serial.println(client.state());
  return false;
}

// --------------------------------------------------
// MQTT callback
// --------------------------------------------------
void callback(char* topic, byte* payload, unsigned int length) {
  char message_buff[100];
  unsigned int x = 0;

  Serial.print("Message arrived [");
  Serial.print(topic);
  Serial.print("] ");

  for (unsigned int i = 0; i < length && i < sizeof(message_buff) - 1; i++) {
    message_buff[i] = (char)payload[i];
    x++;
  }

  message_buff[x] = '\0';

  String msgString = String(message_buff);

  Serial.println("Payload: " + msgString);

  if (msgString.length() < 3) {
    Serial.println("Payload for kort - ignoreres");
    return;
  }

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

    default:
      Serial.println("Ukendt kommando");
      break;
  }

  send_measure_data();
}

// --------------------------------------------------
// Read sensors + publish JSON
// --------------------------------------------------
void send_measure_data() {
#ifdef Dallas_DS18B20
  float temperature = NAN;
  int tries = 0;

  do {
    DS18B20.requestTemperatures();
    temperature = DS18B20.getTempCByIndex(0);
    delay(100);
    tries++;
    yield();
  } while ((temperature == 85.0 || temperature == -127.0) && tries < 10);
#endif

  readingIn = analogRead(AnalogIn);
  rssi = WiFi.RSSI();

  String json = "{";

#ifdef Dallas_DS18B20
  json += "\"temperature\": " + String(temperature) + ",";
#endif

  json += "\"rssi\": " + String(rssi) + ",";
  json += "\"analog\": " + String(readingIn) + ",";
  json += "\"restart_counter\": " + String(restartCounter) + ",";
  json += "\"relay_1\": " + String(digitalRead(R0)) + ",";
  json += "\"relay_2\": " + String(digitalRead(R1));
  json += "}";

  char jsonChar[220];
  json.toCharArray(jsonChar, sizeof(jsonChar));

  if (client.connected()) {
    if (client.publish(mqtt_topic, jsonChar)) {
      Serial.print("MQTT publish OK: ");
      Serial.println(json);
    } else {
      Serial.println("Ikke sendt (MQTT publish fejl)");
    }
  } else {
    Serial.println("Ikke sendt (MQTT ikke connected)");
  }
}

// --------------------------------------------------
// WiFi supervision
// --------------------------------------------------
void check_wifi_connection() {
  if (WiFi.status() == WL_CONNECTED) {
    return;
  }

  Serial.println("WiFi mistet! Forsøger reconnect...");

  client.disconnect();
  WiFi.disconnect(true);
  delay(100);

  if (connectToWifiWithLimit(WIFI_RETRY_PER_AP_RECONNECT)) {
    client.setServer(mqtt_server, MQTT_PORT);

    Serial.println("WiFi genoprettet!");
    Serial.print("Ny IP: ");
    Serial.println(WiFi.localIP());

    rssi = WiFi.RSSI();
    return;
  }

  restartDevice("Maks. antal WiFi reconnect-forsøg nået. Genstarter...");
}

// --------------------------------------------------
// SETUP
// --------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(200);

  Serial.println();
  Serial.println("Booting...");

  loadRestartCounter();

  pinMode(R0, OUTPUT);
  pinMode(R1, OUTPUT);

  digitalWrite(R0, LOW);
  digitalWrite(R1, LOW);

#ifdef Dallas_DS18B20
  DS18B20.begin();
#endif

#ifdef Sensirion_SHT21
  Wire.begin(D2, D1);
#endif

#ifdef Adafruit_AHT0
  Wire.begin(D2, D1);

  if (!aht.begin()) {
    Serial.println("Kunne ikke finde AHT20 sensor!");
    while (true) {
      delay(100);
      yield();
    }
  }

  Serial.println("AHT20 sensor fundet");
#endif

  client.setCallback(callback);
  client.setKeepAlive(30);
  client.setSocketTimeout(10);

  if (!connectToWifiWithLimit(WIFI_RETRY_PER_AP)) {
    restartDevice("WiFi kunne ikke forbindes ved opstart. Genstarter...");
  }

  connectMqtt();
}

// --------------------------------------------------
// LOOP
// --------------------------------------------------
void loop() {
  unsigned long currentMillis = millis();

  check_wifi_connection();

  if (WiFi.status() == WL_CONNECTED) {
    if (!client.connected()) {
      if (currentMillis - lastMqttReconnectAttempt >= MQTT_RETRY_DELAY_MS) {
        lastMqttReconnectAttempt = currentMillis;
        connectMqtt();
      }
    } else {
      client.loop();
    }
  } else {
    Serial.println("Ingen WiFi - venter...");
    delay(1000);
  }

  if (currentMillis - previousStatusMillis >= STATUS_INTERVAL_MS) {
    previousStatusMillis = currentMillis;

    if (client.connected()) {
      send_measure_data();
    }
  }

  yield();
}