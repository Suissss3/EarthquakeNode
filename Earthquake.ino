#include <WiFi.h>
#include <esp_now.h>
#include <Wire.h>
#include <MPU6050.h>

#define BUZZER 25
#define LED 26

MPU6050 mpu;

bool localAlarm = false;
bool remoteAlarm = false;
unsigned long remoteAlarmStart = 0;
const unsigned long ALARM_DURATION = 3000; // 3 seconds for remote alarms

// === Peers ===
// Replace with the MAC addresses of FIRE and WATER nodes
uint8_t peers[][6] = {
  {0x00, 0x70, 0x07, 0x1E, 0x1F, 0x94},   // FIRE node
  {0xD4, 0xE9, 0xF4, 0xE2, 0x04, 0x80}    // WATER node
};

struct struct_message { char msg[32]; };

// === ESP-NOW receive callback ===
void onReceive(const esp_now_recv_info_t *info, const uint8_t *incomingData, int len) {
  struct_message incomingMessage;
  memcpy(&incomingMessage, incomingData, sizeof(incomingMessage));
  String msg = String(incomingMessage.msg);
  Serial.print("Received message: ");
  Serial.println(msg);

  // Trigger remote alarm for 3 seconds if FIRE or WATER detected
  if (msg == "FIRE" || msg == "WATER") {
    remoteAlarm = true;
    remoteAlarmStart = millis();
  }
}

// === Add peers ===
void addPeers() {
  for (int i = 0; i < sizeof(peers)/6; i++) {
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, peers[i], 6);
    peerInfo.channel = 0;
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);
  }
}

// === Send message to all peers ===
void sendMessage(const char* message) {
  struct_message msg;
  strcpy(msg.msg, message);
  for (int i = 0; i < sizeof(peers)/6; i++) {
    esp_now_send(peers[i], (uint8_t *)&msg, sizeof(msg));
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(BUZZER, OUTPUT);
  pinMode(LED, OUTPUT);

  // Initialize I2C and MPU6050
  Wire.begin();
  mpu.initialize();
  if (!mpu.testConnection()) {
    Serial.println("MPU6050 connection failed!");
    while (1);
  }
  Serial.println("MPU6050 ready.");

  // ESP-NOW setup
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    return;
  }

  esp_now_register_recv_cb(onReceive);
  addPeers();
}

void loop() {
  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);

  // Convert raw values to g-force (approx)
  float accelX = ax / 16384.0;
  float accelY = ay / 16384.0;
  float accelZ = az / 16384.0;

  Serial.print("Accel X: "); Serial.print(accelX);
  Serial.print(" | Y: "); Serial.print(accelY);
  Serial.print(" | Z: "); Serial.println(accelZ);

  // Local quake detection (threshold ~2g)
  if (abs(accelX) > 1.0 || abs(accelY) > 1.0 || abs(accelZ) > 1.0) {
    Serial.println("🌍 QUAKE detected locally! Sending alarm...");
    sendMessage("QUAKE"); // notify Fire & Water nodes
    localAlarm = true;
  } else {
    localAlarm = false;
  }

  // Check if remote alarm expired
  if (remoteAlarm && (millis() - remoteAlarmStart >= ALARM_DURATION)) {
    remoteAlarm = false;
  }

  // Alarm ON if local or remote triggered
  if (localAlarm || remoteAlarm) {
    digitalWrite(BUZZER, HIGH);
    digitalWrite(LED, HIGH);
  } else {
    digitalWrite(BUZZER, LOW);
    digitalWrite(LED, LOW);
  }

  delay(200);
}