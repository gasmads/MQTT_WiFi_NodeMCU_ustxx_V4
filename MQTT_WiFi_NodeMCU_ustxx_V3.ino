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

#include <DallasTemperature.h>
#include <SHT2x.h>
#include <Adafruit_AHTX0.h>

#define R0 2
#define R1 14

#define SLEEP_DELAY_IN_SECONDS  10
#define ONE_WIRE_BUS 4
#define MQTT_MAX_PACKET_SIZE 256

const int AnalogIn  = A0;
int readingIn = 0;
const char* mqtt_server;

unsigned long previousMillis = 0;
long rssi;
const long interval = 60000;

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
// SETUP
// -----------------------------------------
void setup() {

  Serial.begin(115200);

  setup_wifi();

#ifdef Dallas_DS18B20
  DS18B20.begin();
#endif

  client.setServer(mqtt_server, 1883);
  client.setKeepAlive(30);
  client.setSocketTimeout(10);
  client.setCallback(callback);

  WiFi.setSleepMode(WIFI_NONE_SLEEP);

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
}


// -----------------------------------------
// WiFi Setup
// -----------------------------------------
void setup_wifi() {

  delay(10);

  WiFi.hostname(hostname);

  for(int i=0; i<(sizeof(ap)/sizeof(ap[0])); i++){

    Serial.println();
    Serial.print("Connecting to ");
    Serial.println(ap[i].ssid);

    WiFi.begin(ap[i].ssid, ap[i].password);

    int retry = 0;

    while (WiFi.status() != WL_CONNECTED && retry < 20) {

      delay(500);
      Serial.print(".");
      retry++;
    }

    if(WiFi.status() == WL_CONNECTED ){

      mqtt_server = ap[i].mqtt_server;
      break;
    }
  }

  Serial.println("");
  Serial.println("WiFi connected");
  Serial.println(WiFi.localIP());

  rssi = WiFi.RSSI();

  Serial.print("RSSI:");
  Serial.println(rssi);

  Serial.print("Hostname: ");
  Serial.println(WiFi.hostname());

  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);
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

  for (int i = 0; i < length; i++) {

    message_buff[i] = payload[i];
    x++;
  }

  message_buff[x] = '\0';

  String msgString = String(message_buff);

  Serial.println("Payload: " + msgString);

  switch (msgString[0]){

    case '0':
      if(msgString[2]=='1'){
        digitalWrite(R0, HIGH);
        digitalWrite(R1, HIGH);
      } else {
        digitalWrite(R0, LOW);
        digitalWrite(R1, LOW);
      }
    break;

    case '1':
      if(msgString[2]=='1'){
        digitalWrite(R0, HIGH);
      } else {
        digitalWrite(R0, LOW);
      }
    break;

    case '2':
      if(msgString[2]=='1'){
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
void send_messure_data(){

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
  "\"temperature\": \"" + String(temperature) + "\","
  "\"rssi\": \"" + String(rssi) + "\","
  "\"analog\": \"" + String(readingIn) + "\","
  "\"relay_1\": \"" + digitalRead(R0) + "\","
  "\"relay_2\": \"" + digitalRead(R1) + "\"}";

  char jsonChar[200];
  json.toCharArray(jsonChar, json.length()+1);

  if(client.publish(mqtt_topic, jsonChar)){
    Serial.println(json);
  }
  else{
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

  for(int i=0; i<(sizeof(ap)/sizeof(ap[0])); i++){

    Serial.print("Forbinder til ");
    Serial.println(ap[i].ssid);

    WiFi.begin(ap[i].ssid, ap[i].password);

    int retry = 0;

    while (WiFi.status() != WL_CONNECTED && retry < 30) {

      delay(500);
      Serial.print(".");
      retry++;

      ESP.wdtFeed();
    }

    if(WiFi.status() == WL_CONNECTED){

      mqtt_server = ap[i].mqtt_server;

      Serial.println("");
      Serial.println("WiFi genoprettet!");
      Serial.println(WiFi.localIP());

      rssi = WiFi.RSSI();

      client.setServer(mqtt_server, 1883);

      return;
    }
  }

  Serial.println("WiFi reconnect fejlede.");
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

    Serial.println("Ingen WiFi – venter...");
    delay(2000);
  }

  if (currentMillis - previousMillis >= interval) {

    previousMillis = currentMillis;

    if(client.connected()){
      send_messure_data();
    }
  }

  ESP.wdtFeed();
}