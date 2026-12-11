
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <time.h>

// =====================================
// 1. Wi-Fi
// =====================================

const char* ssid = "403CLASS";
const char* password = "403CLASS";

// =====================================
// 2. 핀 설정
// =====================================

#define DHTPIN D5
#define DHTTYPE DHT11
#define BUZZER D7

// =====================================
// 3. 장치 설정
// =====================================

LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT dht(DHTPIN, DHTTYPE);

ESP8266WebServer server(80);

// =====================================
// 4. 한국 시간
// =====================================

const long GMT_OFFSET = 9 * 3600;
const int DAYLIGHT_OFFSET = 0;

// =====================================
// 5. 상태 변수
// =====================================

float temperature = 0;
float humidity = 0;

bool sensorAvailable = false;
bool ntpConfigured = false;
bool alarmEnabled = true;
bool buzzerActive = false;
bool showTemperature = true;

unsigned long lastDisplayUpdate = 0;
unsigned long lastSensorRead = 0;
unsigned long lastEnvDisplay = 0;
unsigned long lastWiFiCheck = 0;
unsigned long buzzerStart = 0;

long previousMinute = -1;

// =====================================
// 6. 부저 제어
// =====================================

void beep() {

  digitalWrite(BUZZER, HIGH);

  buzzerStart = millis();
  buzzerActive = true;
}

void updateBuzzer() {

  if (buzzerActive &&
      millis() - buzzerStart >= 200) {

    digitalWrite(BUZZER, LOW);
    buzzerActive = false;
  }
}

// =====================================
// 7. 웹 대시보드 HTML
// =====================================

const char webpage[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ko">
<head>
<meta charset="UTF-8">
<meta name="viewport"
content="width=device-width, initial-scale=1.0">

<title>Digital Clock Dashboard</title>

<style>

* {
  box-sizing: border-box;
}

body {
  margin: 0;
  padding: 20px;
  font-family: Arial, sans-serif;
  background: #101827;
  color: white;
}

.container {
  max-width: 600px;
  margin: auto;
}

h1 {
  text-align: center;
  color: #60a5fa;
}

.card {
  background: #1e293b;
  padding: 22px;
  border-radius: 15px;
  margin: 15px 0;
}

.clock {
  font-size: 42px;
  text-align: center;
  font-weight: bold;
}

.info {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 12px;
}

.value {
  font-size: 30px;
  color: #38bdf8;
  margin-top: 10px;
}

button {
  width: 100%;
  padding: 14px;
  margin-top: 10px;
  border: none;
  border-radius: 9px;
  font-size: 16px;
  cursor: pointer;
  color: white;
  background: #2563eb;
}

button:active {
  opacity: 0.7;
}

.off {
  background: #64748b;
}

.help {
  line-height: 1.8;
  color: #cbd5e1;
}

.status {
  text-align: center;
  color: #4ade80;
}

</style>
</head>

<body>

<div class="container">

<h1> DIGITAL CLOCK </h1>

<p class="status" id="connection">
Connecting...
</p>

<div class="card">

<p style="text-align:center">
CURRENT TIME
</p>

<div class="clock" id="clock">
--:--:--
</div>

<p style="text-align:center"
id="date">
Waiting...
</p>

</div>

<div class="info">

<div class="card">
TEMPERATURE
<div class="value" id="temp">-- ℃</div>
</div>

<div class="card">
HUMIDITY
<div class="value" id="hum">-- %</div>
</div>

</div>

<div class="card">

<h3>BUZZER CONTROL</h3>

<button onclick="testBuzzer()">
부저 테스트
</button>

<button id="alarmButton"
onclick="toggleAlarm()">
매분 알림 ON
</button>

<p id="alarmStatus">
Alarm: ON
</p>

</div>

<div class="card">

<h3>사용 설명 / HELP</h3>

<div class="help">

1. ESP8266과 동일한 Wi-Fi에 연결합니다.<br>

2. 브라우저에서 ESP8266 IP 주소로 접속합니다.<br>

3. 현재 시간과 온도, 습도를 확인합니다.<br>

4. 부저 테스트 버튼으로 부저를 직접 작동시킵니다.<br>

5. 매분 알림 버튼으로 정각 알림을 켜거나 끕니다.<br>

6. 데이터는 자동으로 갱신됩니다.

</div>

</div>

</div>

<script>

let alarmState = true;

async function updateData() {

  try {

    const response =
      await fetch('/api/status');

    if (!response.ok) {
      throw new Error('Connection error');
    }

    const data = await response.json();

    document.getElementById('clock').innerText =
      data.time;

    document.getElementById('date').innerText =
      data.date;

    document.getElementById('temp').innerText =
      data.temperature + ' ℃';

    document.getElementById('hum').innerText =
      data.humidity + ' %';

    alarmState = data.alarm;

    document.getElementById('alarmStatus').innerText =
      alarmState ? 'Alarm: ON' : 'Alarm: OFF';

    document.getElementById('alarmButton').innerText =
      alarmState ? '매분 알림 ON' : '매분 알림 OFF';

    document.getElementById('alarmButton').className =
      alarmState ? '' : 'off';

    document.getElementById('connection').innerText =
      'ESP8266 CONNECTED';

  } catch(error) {

    document.getElementById('connection').innerText =
      'Connection Failed';

  }
}

async function testBuzzer() {

  try {

    await fetch('/api/buzzer', {
      method: 'POST'
    });

  } catch(error) {

    alert('부저 제어 실패');

  }
}

async function toggleAlarm() {

  try {

    const response = await fetch('/api/alarm', {
      method: 'POST'
    });

    const data = await response.json();

    alarmState = data.alarm;

    updateData();

  } catch(error) {

    alert('알림 설정 실패');

  }
}

updateData();

setInterval(updateData, 1000);

</script>

</body>
</html>
)rawliteral";

// =====================================
// 8. 웹사이트 메인 페이지
// =====================================

void handleRoot() {

  server.send_P(
    200,
    "text/html; charset=utf-8",
    webpage
  );
}

// =====================================
// 9. 상태 데이터 전송
// =====================================

void handleStatus() {

  time_t now = time(nullptr);

  char timeBuffer[12] = "--:--:--";
  char dateBuffer[16] = "Waiting";

  if (now > 1700000000) {

    struct tm timeInfo;

    if (localtime_r(&now, &timeInfo)) {

      strftime(
        timeBuffer,
        sizeof(timeBuffer),
        "%H:%M:%S",
        &timeInfo
      );

      strftime(
        dateBuffer,
        sizeof(dateBuffer),
        "%Y-%m-%d",
        &timeInfo
      );
    }
  }

  String json = "{";

  json += "\"time\":\"";
  json += timeBuffer;
  json += "\",";

  json += "\"date\":\"";
  json += dateBuffer;
  json += "\",";

  json += "\"temperature\":";

  if (sensorAvailable) {
    json += String(temperature, 1);
  } else {
    json += "null";
  }

  json += ",\"humidity\":";

  if (sensorAvailable) {
    json += String(humidity, 0);
  } else {
    json += "null";
  }

  json += ",\"alarm\":";
  json += alarmEnabled ? "true" : "false";

  json += "}";

  server.send(
    200,
    "application/json",
    json
  );
}

// =====================================
// 10. 웹 부저 테스트
// =====================================

void handleBuzzer() {

  beep();

  server.send(
    200,
    "application/json",
    "{\"success\":true}"
  );
}

// =====================================
// 11. 매분 알림 ON/OFF
// =====================================

void handleAlarm() {

  alarmEnabled = !alarmEnabled;

  String json = "{\"alarm\":";

  json += alarmEnabled ? "true" : "false";

  json += "}";

  server.send(
    200,
    "application/json",
    json
  );
}

// =====================================
// 12. 웹서버 시작
// =====================================

void startWebServer() {

  server.on("/", HTTP_GET, handleRoot);

  server.on(
    "/api/status",
    HTTP_GET,
    handleStatus
  );

  server.on(
    "/api/buzzer",
    HTTP_POST,
    handleBuzzer
  );

  server.on(
    "/api/alarm",
    HTTP_POST,
    handleAlarm
  );

  server.begin();

  Serial.println("Web Server Started!");
}

// =====================================
// 13. SETUP
// =====================================

void setup() {

  Serial.begin(115200);

  pinMode(BUZZER, OUTPUT);
  digitalWrite(BUZZER, LOW);

  Wire.begin(D2, D1);

  lcd.init();
  lcd.backlight();

  dht.begin();

  lcd.print("Digital Clock");
  lcd.setCursor(0, 1);
  lcd.print("Starting...");

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  lcd.clear();
  lcd.print("Connecting WiFi");

  unsigned long startTime = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - startTime < 15000) {

    delay(250);
    yield();
  }

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("WiFi Connected!");

    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());

    configTime(
      GMT_OFFSET,
      DAYLIGHT_OFFSET,
      "pool.ntp.org",
      "time.google.com"
    );

    ntpConfigured = true;

    lcd.clear();
    lcd.print("WiFi Connected");

    startWebServer();

  } else {

    Serial.println("WiFi Connection Failed");

    lcd.clear();
    lcd.print("WiFi Failed");
  }

  delay(1000);
  lcd.clear();
}

// =====================================
// 14. LOOP
// =====================================

void loop() {

  unsigned long now = millis();

  // 웹서버 처리
  if (WiFi.status() == WL_CONNECTED) {
    server.handleClient();
  }

  // Wi-Fi 재연결
  if (now - lastWiFiCheck >= 10000) {

    lastWiFiCheck = now;

    if (WiFi.status() != WL_CONNECTED) {

      ntpConfigured = false;
      WiFi.reconnect();

    } else if (!ntpConfigured) {

      configTime(
        GMT_OFFSET,
        DAYLIGHT_OFFSET,
        "pool.ntp.org",
        "time.google.com"
      );

      ntpConfigured = true;
    }
  }

  // 현재 시간
  time_t currentTime = time(nullptr);

  bool timeAvailable =
    currentTime > 1700000000;

  struct tm timeInfo;

  if (timeAvailable &&
      localtime_r(&currentTime, &timeInfo)) {

    // 매분 정각 알림
    long currentMinute = currentTime / 60;

    if (previousMinute == -1) {

      previousMinute = currentMinute;

    } else if (currentMinute != previousMinute) {

      previousMinute = currentMinute;

      if (alarmEnabled) {
        beep();
      }
    }

    // LCD 시간 표시
    if (now - lastDisplayUpdate >= 500) {

      lastDisplayUpdate = now;

      char buffer[17];

      snprintf(
        buffer,
        sizeof(buffer),
        "Time: %02d:%02d:%02d",
        timeInfo.tm_hour,
        timeInfo.tm_min,
        timeInfo.tm_sec
      );

      lcd.setCursor(0, 0);
      lcd.print(buffer);
    }

  } else {

    lcd.setCursor(0, 0);
    lcd.print("Time Sync Wait  ");
  }

  // 부저 제어
  updateBuzzer();

  // 온습도 측정
  if (now - lastSensorRead >= 2000) {

    lastSensorRead = now;

    float h = dht.readHumidity();
    float t = dht.readTemperature();

    if (!isnan(h) && !isnan(t)) {

      humidity = h;
      temperature = t;

      sensorAvailable = true;
    }
  }

  // 온도 / 습도 교대 표시
  if (now - lastEnvDisplay >= 2000) {

    lastEnvDisplay = now;

    showTemperature = !showTemperature;

    lcd.setCursor(0, 1);

    if (sensorAvailable) {

      if (showTemperature) {

        lcd.print("Temp: ");
        lcd.print(temperature, 1);
        lcd.print(" C     ");

      } else {

        lcd.print("Humidity: ");
        lcd.print(humidity, 0);
        lcd.print("%   ");
      }

    } else {

      lcd.print("Sensor Reading  ");
    }
  }

  yield();
}
