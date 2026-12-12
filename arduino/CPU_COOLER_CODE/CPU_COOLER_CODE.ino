// CoolCore - CPU cooling simulator
// The thermistor is the CPU and the DHT11 is the room.
// The pot is the CPU load, the button stops the fan and the tilt switch is the case.
// LEDs, fan and buzzer change depending on how hot the CPU is and how much load it has.
// The yellow and red limits can be changed from the Node-RED dashboard.

#include <DHT.h>

// ----- Pins -----
const int THERMISTOR_PIN = A0;
const int POT_PIN = A1;
const int GREEN_LED = A2;
const int YELLOW_LED = A3;
const int RED_LED = A4;
const int BUZZER_PIN = A5;
const int DHT_PIN = 2;
const int TILT_PIN = 3;
const int MOTOR_IN1 = 4;         // L293D pin 2, sets the direction
const int MOTOR_EN = 5;          // L293D pin 1, sets the speed (PWM)
const int BUTTON_PIN = 7;

// ----- Thermistor calibration -----
// two points I measured myself
const float RAW_LOW = 485.0;    // raw value with the room at 21 °C
const float TEMP_LOW = 21.0;
const float RAW_HIGH = 573.0;   // second point, same steps as before
const float TEMP_HIGH = 38.0;

// ----- Temperature limits -----
// not const because the dashboard can change them
float warmTemp = 23.0;          // yellow + fan at 70 %
float hotTemp = 25.0;           // red + fan at 100 % + alarm

// ----- CPU load limits -----
const int LOAD_WARM = 50;       // yellow from 50 %
const int LOAD_HOT = 95;        // red from 95 % (the pot never gets to 100)

// ----- Status levels -----
const int LEVEL_GREEN = 0;
const int LEVEL_YELLOW = 1;
const int LEVEL_RED = 2;

// ----- Fan speeds -----
const int FAN_MEDIUM = 70;      // below 40 % the motor doesn't start
const int FAN_FULL = 100;

// ----- Buzzer -----
const unsigned long BEEP_ON = 200;     // beep 0.2 s
const unsigned long BEEP_OFF = 800;    // quiet 0.8 s
unsigned long lastBeepChange = 0;
bool buzzerOn = false;
bool alarmActive = false;              // true if the CPU is red or the case is open

// ----- DHT11 -----
DHT dht(DHT_PIN, DHT11);

// ----- Timing -----
unsigned long lastReading = 0;
const unsigned long INTERVAL = 2000;   // read every 2 s, the DHT11 is slow

void setup() {
  Serial.begin(9600);
  dht.begin();
  pinMode(BUTTON_PIN, INPUT_PULLUP);   // internal resistor, so pressed = LOW
  pinMode(TILT_PIN, INPUT_PULLUP);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(MOTOR_EN, OUTPUT);
  pinMode(MOTOR_IN1, OUTPUT);
  digitalWrite(MOTOR_IN1, HIGH);       // fan always spins the same way
}

void loop() {
  // check the emergency button all the time so the fan stops straight away
  if (readButton() == 1) {
    setFanSpeed(0);
  }

  // buzzer also every loop so the beeps keep the right rhythm
  updateBuzzer();

  // see if Node-RED sent a new limit
  readCommand();

  // everything else every 2 seconds (millis, no delay)
  if (millis() - lastReading >= INTERVAL) {
    lastReading = millis();

    // CPU temperature
    int raw = readRaw();
    float cpuTemp = rawToCelsius(raw);

    // inputs
    int load = readLoad();
    int buttonPressed = readButton();
    int caseOpen = readCaseOpen();

    // status from temperature and load, the worst one wins
    int level = getLevel(cpuTemp, load);
    showStatus(level);

    // fan
    int fanPercent = decideFanSpeed(level, buttonPressed);
    setFanSpeed(fanPercent);

    // alarm if it's red or the case is open
    alarmActive = (level == LEVEL_RED) || (caseOpen == 1);

    // room temperature and humidity
    float roomTemp = dht.readTemperature();
    float humidity = dht.readHumidity();

    // if the DHT11 fails, send an error and skip this round
    if (isnan(roomTemp) || isnan(humidity)) {
      Serial.println("ERROR:DHT");
      return;
    }

    sendData(raw, cpuTemp, roomTemp, humidity, load, buttonPressed, caseOpen, fanPercent);
  }
}

// reads the thermistor (0-1023)
int readRaw() {
  return analogRead(THERMISTOR_PIN);
}

// turns the raw value into °C with a straight line between my two points
float rawToCelsius(int raw) {
  float degreesPerStep = (TEMP_HIGH - TEMP_LOW) / (RAW_HIGH - RAW_LOW);
  return TEMP_LOW + (raw - RAW_LOW) * degreesPerStep;
}

// reads the pot and turns it into 0-100 %
int readLoad() {
  int raw = analogRead(POT_PIN);
  return map(raw, 0, 1023, 0, 100);
}

// 1 if the button is pressed, 0 if not
int readButton() {
  if (digitalRead(BUTTON_PIN) == LOW) {
    return 1;
  }
  return 0;
}

// 1 if the case is open (tilted), 0 if it's closed
int readCaseOpen() {
  if (digitalRead(TILT_PIN) == HIGH) {
    return 1;
  }
  return 0;
}

// gets a level from the temperature and another from the load,
// and keeps the worst one (cool CPU but 95 % load = red)
int getLevel(float cpuTemp, int load) {
  int tempLevel = LEVEL_GREEN;
  if (cpuTemp >= hotTemp) {
    tempLevel = LEVEL_RED;
  } else if (cpuTemp >= warmTemp) {
    tempLevel = LEVEL_YELLOW;
  }

  int loadLevel = LEVEL_GREEN;
  if (load >= LOAD_HOT) {
    loadLevel = LEVEL_RED;
  } else if (load >= LOAD_WARM) {
    loadLevel = LEVEL_YELLOW;
  }

  return max(tempLevel, loadLevel);
}

// turns on the right LED
void showStatus(int level) {
  // first turn them all off
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(YELLOW_LED, LOW);
  digitalWrite(RED_LED, LOW);

  if (level == LEVEL_GREEN) {
    digitalWrite(GREEN_LED, HIGH);
  } else if (level == LEVEL_YELLOW) {
    digitalWrite(YELLOW_LED, HIGH);
  } else {
    digitalWrite(RED_LED, HIGH);
  }
}

// green = off, yellow = 70 %, red = 100 %
// if the emergency button is pressed it's always off
int decideFanSpeed(int level, int buttonPressed) {
  if (buttonPressed == 1) {
    return 0;
  }
  if (level == LEVEL_GREEN) {
    return 0;
  } else if (level == LEVEL_YELLOW) {
    return FAN_MEDIUM;
  } else {
    return FAN_FULL;
  }
}

// sets the fan speed, analogWrite goes from 0 to 255
void setFanSpeed(int percent) {
  int pwm = map(percent, 0, 100, 0, 255);
  analogWrite(MOTOR_EN, pwm);
}

// beep beep beep while there's an alarm, without delay
void updateBuzzer() {
  if (!alarmActive) {
    digitalWrite(BUZZER_PIN, LOW);
    buzzerOn = false;
    return;
  }

  // short beep, longer silence
  unsigned long waitTime;
  if (buzzerOn) {
    waitTime = BEEP_ON;
  } else {
    waitTime = BEEP_OFF;
  }

  // when the time is up, switch on/off
  if (millis() - lastBeepChange >= waitTime) {
    lastBeepChange = millis();
    buzzerOn = !buzzerOn;
    digitalWrite(BUZZER_PIN, buzzerOn ? HIGH : LOW);
  }
}

// reads what the dashboard sends, like "WARM:23" or "HOT:25",
// and changes the limit
void readCommand() {
  if (Serial.available() > 0) {
    String command = Serial.readStringUntil('\n');   // read the whole line
    command.trim();                                   // remove spaces and \r

    if (command.startsWith("WARM:")) {
      warmTemp = command.substring(5).toFloat();      // number after "WARM:"
    } else if (command.startsWith("HOT:")) {
      hotTemp = command.substring(4).toFloat();       // number after "HOT:"
    }
  }
}

// sends everything in one line for Node-RED, like:
// RAW:485;CPU:21.0;AMB:21.0;HUM:45;LOAD:10;BTN:0;CASE:0;FAN:0;ALARM:0
void sendData(int raw, float cpuTemp, float roomTemp, float humidity, int load,
              int buttonPressed, int caseOpen, int fanPercent) {
  Serial.print("RAW:");
  Serial.print(raw);
  Serial.print(";CPU:");
  Serial.print(cpuTemp, 1);
  Serial.print(";AMB:");
  Serial.print(roomTemp, 1);
  Serial.print(";HUM:");
  Serial.print(humidity, 0);
  Serial.print(";LOAD:");
  Serial.print(load);
  Serial.print(";BTN:");
  Serial.print(buttonPressed);
  Serial.print(";CASE:");
  Serial.print(caseOpen);
  Serial.print(";FAN:");
  Serial.print(fanPercent);
  Serial.print(";ALARM:");
  Serial.println(alarmActive ? 1 : 0);   // println at the end = new line
}