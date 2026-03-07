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

#define Dallas_DS18B20  // Is there a DS18B20 attached
//#define Sensirion_SHT21 // Is there a SHT21, HTU21 attached
//#define Adafruit_AHT0     // Is there a AHT10, 20 or 30 attached

#include "config.h"
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <Streaming.h>
#include <OneWire.h>
#include <Wire.h>

#include <DallasTemperature.h>
#include <SHT2x.h>
#include <Adafruit_AHTX0.h>


#define R0 2            // Relay 0 D4
#define R1 14           // Relay 1 D5

#define SLEEP_DELAY_IN_SECONDS  10
#define ONE_WIRE_BUS 4  // DS18B20 on GPIO04 = D2
#define MQTT_MAX_PACKET_SIZE 256

const int AnalogIn  = A0;
int readingIn = 0;
const char* mqtt_server;

// Timing
unsigned long previousMillis = 0;
long rssi;
const long interval = 60000;  // send data hvert minut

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
  setup_wifi();  // initial WiFi forbindelse
  
  #ifdef Dallas_DS18B20
    DS18B20.begin();
  #endif
  
  client.setServer(mqtt_server, 1883);
  client.setCallback(callback);
  
  pinMode(R0, OUTPUT);    
  pinMode(R1, OUTPUT);    
  digitalWrite(R0, LOW);
  digitalWrite(R1, LOW);

  #ifdef Sensirion_SHT21
    Wire.begin(D2, D1);  // SDA, SCL
  #endif
  #ifdef Adafruit_AHT0
    Wire.begin(D2, D1);  // SDA, SCL
    if (!aht.begin()) {
      Serial.println("Kunne ikke finde AHT20 sensor!");
      while (1) delay(10);
    }
    Serial.println("AHT20 sensor fundet");
  #endif
  ESP.wdtEnable(10000); // watchdog
}


// -----------------------------------------
// WiFi-opsætning
// -----------------------------------------
void setup_wifi() {
  delay(10);
  WiFi.hostname(hostname); // ESP8266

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
  Serial.println("IP address: ");
  Serial.println(WiFi.localIP());
  rssi = WiFi.RSSI();
  Serial.print("RSSI:");
  Serial.println(rssi);
  Serial.print("Hostname: ");
  Serial.println(WiFi.hostname());
  WiFi.setAutoReconnect(true);  // automatisk genforbindelse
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
  String strTopic = String(topic);
  Serial.println("Payload: " + msgString);

  switch (msgString[0]){
    case '0':
      if(msgString[2]=='1'){
        digitalWrite(R0, HIGH);
        digitalWrite(R1, HIGH);
        Serial.println("Tænd");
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
// Send måledata til MQTT
// -----------------------------------------
void send_messure_data(){
  #ifdef Dallas_DS18B20
    float temperature;
    do {
      DS18B20.requestTemperatures(); 
      temperature = DS18B20.getTempCByIndex(0);
      delay(100);
    } while (temperature == 85.0 || temperature == (-127.0));

    char result[8];
    dtostrf(temperature, 6, 2, result);
  #endif
  
  #ifdef Sensirion_SHT21
    sht.read();
    float temperature = sht.getTemperature(); 
    float humidity = sht.getHumidity();
  #endif

  #ifdef Adafruit_AHT0
    sensors_event_t humidity, temp;
    aht.getEvent(&humidity, &temp);

    char tempString[8];
    dtostrf(temp.temperature, 1, 2, tempString);

    char humString[8];
    dtostrf(humidity.relative_humidity, 1, 2, humString);
  #endif

  readingIn = analogRead(AnalogIn);
  rssi = WiFi.RSSI();

  String json =
  "{"
  #ifdef Dallas_DS18B20
    "\"temperature\": \"" + String(temperature) + "\","
  #endif
  "\"rssi\": \"" + String(rssi) + "\","
  #ifdef Sensirion_SHT21
    "\"temperature\": \"" + String(temperature) + "\","
    "\"humidity\": \"" + String(humidity) + "\","
  #endif
  #ifdef Adafruit_AHT0
    "\"temperature\": \"" + String(temp.temperature) + "\","
    "\"humidity\": \"" + String(humidity.relative_humidity) + "\","
  #endif
  "\"analog\": \"" + String(readingIn) + "\","
  "\"relay_1\": \"" + digitalRead(R0) + "\","
  "\"relay_2\": \"" + digitalRead(R1) + "\"}";

  char jsonChar[200];
  json.toCharArray(jsonChar, json.length()+1);

  if( client.publish(mqtt_topic, jsonChar)){
    Serial.println(json); 
  } else {
    Serial.println("Ikke sendt (MQTT-fejl)");
  }
}


// -----------------------------------------
// MQTT Genforbindelse
// -----------------------------------------
void reconnect() {
  while (!client.connected()) {
    Serial.print("Attempting MQTT connection...");
    if (client.connect(mqtt_id, mqtt_username, mqtt_password)) {
      Serial.println("connected");
      client.subscribe(mqtt_subscribe);  
      Serial.println("subscribe");
      send_messure_data();
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" prøver igen om 5 sek.");
      delay(5000);
    }
  }
}


// -----------------------------------------
// NYT: WiFi-status kontrol og gendannelse
// -----------------------------------------
void check_wifi_connection() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi mistet! Forsøger at genoprette...");

    WiFi.disconnect();
    delay(1000);

    for(int i=0; i<(sizeof(ap)/sizeof(ap[0])); i++){
      Serial.print("Forsøger at forbinde til ");
      Serial.println(ap[i].ssid);
      
      WiFi.begin(ap[i].ssid, ap[i].password);
      int retry = 0;
      while (WiFi.status() != WL_CONNECTED && retry < 20) {
        delay(500);
        Serial.print(".");
        retry++;
      }

      if(WiFi.status() == WL_CONNECTED){
        mqtt_server = ap[i].mqtt_server;
        Serial.println("");
        Serial.println("WiFi genoprettet!");
        Serial.print("IP: ");
        Serial.println(WiFi.localIP());
        rssi = WiFi.RSSI();
        Serial.print("RSSI: ");
        Serial.println(rssi);
        return;
      }
    }

    Serial.println("Kunne ikke genoprette WiFi. Prøver igen senere.");
  }
}


// -----------------------------------------
// LOOP
// -----------------------------------------
void loop() {
  unsigned long currentMillis = millis();

  check_wifi_connection();  // <-- Tjek WiFi først

  if (WiFi.status() == WL_CONNECTED) {
    if (!client.connected()) {
      ESP.wdtDisable();
      reconnect();
      ESP.wdtEnable(10000);
    }
    client.loop();
  } else {
    Serial.println("Ingen WiFi – venter før næste forsøg...");
    delay(2000);
  }

  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;
    send_messure_data();
  }

  ESP.wdtFeed();
}
