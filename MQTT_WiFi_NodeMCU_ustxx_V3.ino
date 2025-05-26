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


//#define Dallas_DS18B20  // Is there a DS18B20 attached
#define Sensirion_SHT21             // Is there a SHT21, HTU21, 
#include "config.h"
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <Streaming.h>
#include <OneWire.h>
#include <DallasTemperature.h>

#include <Wire.h>
#include <SHT2x.h>


#define R0 2            // Relay 0 D4
#define R1 14           // Relay 1 D5

#define SLEEP_DELAY_IN_SECONDS  10
#define ONE_WIRE_BUS 4  // DS18B20 on arduino GPIO04 corresponds to D2 on physical board
#define MQTT_MAX_PACKET_SIZE 256

const int AnalogIn  = A0;
int readingIn = 0;
const char* mqtt_server;

// Generally, you should use "unsigned long" for variables that hold time
// The value will quickly become too large for an int to store
unsigned long previousMillis = 0;        // will store last time LED was updated
long rssi;

// constants won't change :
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

void setup() {
  // setup serial port
  Serial.begin(115200);
  // setup WiFi
  setup_wifi();
  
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
  ESP.wdtEnable(10000);
}

void setup_wifi() {
  delay(10);
 
  // We start by connecting to a WiFi network

  for(int i=0; i<(sizeof(ap)/sizeof(ap[0])); i++){
    Serial.println();
    Serial.print("Connecting to ");
    Serial.println(ap[i].ssid);
    
    WiFi.begin(ap[i].ssid,ap[i].password);
    int retry = 0;
    while (WiFi.status() != WL_CONNECTED && retry < 20) {
      delay(500);
      Serial.print(".");
      retry++;
    }
      //  Serial.println(ap[i].ssid);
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
}


#ifdef Dallas_DS18B20
  float getTemperature() {
    float temp;
    do {
      DS18B20.requestTemperatures(); 
      temp = DS18B20.getTempCByIndex(0);
      delay(100);
    } while (temp == 85.0 || temp == (-127.0));
    return temp;
  }
#endif

void callback(char* topic, byte* payload, unsigned int length) {
  char message_buff[100];
  int i = 0;
  int x = 0;
  Serial.print("Message arrived [");
  Serial.print(topic);
  Serial.print("] ");
  for (int i = 0; i < length; i++) {
    //Serial.print((char)payload[i]);
    message_buff[i] = payload[i];
    x++;
  }
  message_buff[x] = '\0';
  String msgString = String(message_buff);
  String strTopic = String(topic);
  Serial.println("Payload: " + msgString);

 /* if(strTopic.substring(strTopic.lastIndexOf('R')) == "Relay1"){
    Serial.println("Relay1");
    if(msgString=="On")
      digitalWrite(R0, LOW);
    if(msgString=="Off")   
      digitalWrite(R0, HIGH);
  }
  else if(strTopic.substring(strTopic.lastIndexOf('R')) == "Relay2"){
    Serial.println("Relay2");
    if(msgString=="On")
      digitalWrite(R1, LOW);
    if(msgString=="Off")   
      digitalWrite(R1, HIGH);
  }
  else if(strTopic.substring(strTopic.lastIndexOf('R')) == "Relay3"){
    Serial.println("Relay3");
    if(msgString=="On")
      digitalWrite(R2, LOW);
    if(msgString=="Off")   
      digitalWrite(R2, HIGH);
  }
  else if(strTopic.substring(strTopic.lastIndexOf('R')) == "Relay4"){
    Serial.println("Relay4");
    if(msgString=="On")
      digitalWrite(R3, LOW);
    if(msgString=="Off")   
      digitalWrite(R3, HIGH);
  }
*/
  switch (msgString[0]){
    case '0':     //Det er et alle kald
    if(msgString[2]=='1'){
      digitalWrite(R0, HIGH);
      digitalWrite(R1, HIGH);
    }
    else{
      digitalWrite(R0, LOW);
      digitalWrite(R1, LOW);
    }
    break;
    case '1':
    if(msgString[2]=='1'){
      digitalWrite(R0, HIGH);
    }
    else{
      digitalWrite(R0, LOW);
    }
    break;
    case '2':
    if(msgString[2]=='1'){
      digitalWrite(R1, HIGH);
    }
    else{
      digitalWrite(R1, LOW);
    }
    break;
  }
  send_messure_data();
}

void send_messure_data(){
  // read the input pin

  #ifdef Dallas_DS18B20
    char result[8]; // Buffer big enough for 7-character float 
    float temperature = getTemperature();
    dtostrf(temperature, 6, 2, result);
  #endif
  
  #ifdef Sensirion_SHT21
    sht.read();
    float temperature = sht.getTemperature(); 
    float humidity = sht.getHumidity();
    /*Serial.print(temperature, 1);
    Serial.print("\t");
    Serial.println(humidity, 1);*/
  #endif

  readingIn = analogRead(AnalogIn);    // read the input pin
  rssi = WiFi.RSSI();
  // Convert data to JSON string 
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
  "\"analog\": \"" + String(readingIn) + "\","
  "\"relay_1\": \"" + digitalRead(R0) + "\","
  "\"relay_2\": \"" + digitalRead(R1) + "\"}";
  // Convert JSON string to character array
  // Serial.print("json length: ");
  // Serial.println(json.length()+1);
  char jsonChar[200];
  json.toCharArray(jsonChar, json.length()+1);

  if( client.publish(mqtt_topic,jsonChar)){
    Serial.println(json); 
  }
  else{
    Serial.println("Ikke Sendt");      
  }
}


void reconnect() {
  // Loop until we're reconnected
  while (!client.connected()) {
    Serial.print("Attempting MQTT connection...");
    // Attempt to connect
    Serial.println (mqtt_username);
    Serial.println (mqtt_password);
    if (client.connect(mqtt_id, mqtt_username, mqtt_password)) {
      Serial.println("connected");
      client.subscribe(mqtt_subscribe);  
      Serial.println("subscribe");
      //client.publish(mqtt_topic, "Så er vi igang");
      send_messure_data();
    }
    else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" try again in 5 seconds");
      // Wait 5 seconds before retrying
      delay(5000);
    }
  }
}


void loop() {
  unsigned long currentMillis = millis();
  //Serial.println(currentMillis);
  if (!client.connected()) {
    ESP.wdtDisable();
    reconnect();
    ESP.wdtEnable(10000);
  }
  client.loop();

  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;
    send_messure_data();
  }
  ESP.wdtFeed();
}
