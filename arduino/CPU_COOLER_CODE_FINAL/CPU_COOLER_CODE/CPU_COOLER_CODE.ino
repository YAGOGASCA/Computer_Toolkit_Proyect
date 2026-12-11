// CoolCore - CPU cooling simulator
// Main sketch: thermistor (CPU) + DHT11 (room) + potentiometer (CPU load) + button (emergency stop)
//              + tilt switch (case open) + status LEDs (green / yellow / red) + fan (L293D)
//              + active buzzer (alarm). LEDs, fan and alarm follow CPU temperature AND CPU load.
// The temperature limits can be changed from the Node-RED dashboard (WARM:25 / HOT:28).

#include <DHT.h>

// ----- Pins -----
const int THERMISTOR_PIN = A0;
const int POT_PIN = A1;
const int GREEN_LED = A2;
const int YELLOW_LED = A3;
const int RED_LED = A4;
const int BUZZER_PIN = A5;       // NEW
const int DHT_PIN = 2;
const int TILT_PIN = 3;
const int MOTOR_IN1 = 4;         // L293D pin 2 (Input 1)
const int MOTOR_EN = 5;          // L293D pin 1 (Enable, PWM speed)
const int BUTTON_PIN = 7;

// ----- Thermistor calibration (use your own measured values) -----
const float RAW_LOW = 512.0;    // raw value at room temperature
const float TEMP_LOW = 16.0;    // room temperature in °C
const float RAW_HIGH = 600.0;   // raw value when holding the thermistor
const float TEMP_HIGH = 33.0;   // skin temperature in °C

// ----- Temperature limits for the LEDs, the fan and the alarm -----
// NOT const: they can be changed from the dashboard while the program runs
float warmTemp = 20.0;          // from here: yellow LED + fan at medium speed
float hotTemp = 22.0;           // from here: red LED + fan at full speed + alarm

// ----- CPU load limits (NEW) -----
const int LOAD_WARM = 50;       // from this load (%): yellow
const int LOAD_HOT = 95;       // from this load (%): red + alarm

// ----- Status levels (NEW) -----
const int LEVEL_GREEN = 0;
const int LEVEL_YELLOW = 1;
const int LEVEL_RED = 2;

// ----- Fan speeds -----
const int FAN_MEDIUM = 70;      // % (below ~40 % the motor may not start)
const int FAN_FULL = 100;       // %

// ----- Buzzer timing (NEW) -----
const unsigned long BEEP_ON = 200;     // beep for 0.2 seconds
const unsigned long BEEP_OFF = 800;    // silence for 0.8 seconds
unsigned long lastBeepChange = 0;
bool buzzerOn = false;
bool alarmActive = false;              // true when the CPU is too hot or the case is open

// ----- DHT11 sensor -----
DHT dht(DHT_PIN, DHT11);

// ----- Timing -----
unsigned long lastReading = 0;
const unsigned long INTERVAL = 2000;   // read every 2 seconds (DHT11 is slow)

void setup() {
  Serial.begin(9600);
  dht.begin();
  pinMode(BUTTON_PIN, INPUT_PULLUP);   // use the Arduino's internal resistor
  pinMode(TILT_PIN, INPUT_PULLUP);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);         // NEW
  pinMode(MOTOR_EN, OUTPUT);
  pinMode(MOTOR_IN1, OUTPUT);
  digitalWrite(MOTOR_IN1, HIGH);       // the fan always turns in the same direction
}

void loop() {
  // Emergency button is checked on every loop, so the fan stops instantly
  if (readButton() == 1) {
    setFanSpeed(0);
  }

  // NEW: the buzzer is updated on every loop so the beeps have the right rhythm
  updateBuzzer();

  // Check if Node-RED sent a new limit
  readCommand();

  if (millis() - lastReading >= INTERVAL) {
    lastReading = millis();

    // Thermistor (CPU)
    int raw = readRaw();
    float cpuTemp = rawToCelsius(raw);

    // Inputs
    int load = readLoad();
    int buttonPressed = readButton();
    int caseOpen = readCaseOpen();

    // NEW: status level from temperature AND load (the worst of the two)
    int level = getLevel(cpuTemp, load);
    showStatus(level);                  // LEDs

    // Fan
    int fanPercent = decideFanSpeed(level, buttonPressed);
    setFanSpeed(fanPercent);

    // Alarm: red level (too hot or too much load) or case open
    alarmActive = (level == LEVEL_RED) || (caseOpen == 1);

    // DHT11 (room)
    float roomTemp = dht.readTemperature();
    float humidity = dht.readHumidity();

    if (isnan(roomTemp) || isnan(humidity)) {
      Serial.println("ERROR:DHT");
      return;
    }

    sendData(raw, cpuTemp, roomTemp, humidity, load, buttonPressed, caseOpen, fanPercent);
  }
}

// Reads the analog value of the thermistor (0-1023)
int readRaw() {
  return analogRead(THERMISTOR_PIN);
}

// Converts the raw value to °C with a straight line between two points
float rawToCelsius(int raw) {
  float degreesPerStep = (TEMP_HIGH - TEMP_LOW) / (RAW_HIGH - RAW_LOW);
  return TEMP_LOW + (raw - RAW_LOW) * degreesPerStep;
}

// Reads the potentiometer and converts 0-1023 to 0-100 %
int readLoad() {
  int raw = analogRead(POT_PIN);
  return map(raw, 0, 1023, 0, 100);
}

// Returns 1 if the button is pressed, 0 if not
int readButton() {
  if (digitalRead(BUTTON_PIN) == LOW) {
    return 1;
  }
  return 0;
}

// Returns 1 if the case is open (switch tilted), 0 if closed (switch upright)
int readCaseOpen() {
  if (digitalRead(TILT_PIN) == HIGH) {
    return 1;
  }
  return 0;
}

// NEW: decides the status level from the CPU temperature and the CPU load.
// It takes the worst of the two: e.g. cool CPU but 95 % load -> red.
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

  return max(tempLevel, loadLevel);   // the highest (worst) level wins
}

// Turns on one LED depending on the status level: green, yellow or red
void showStatus(int level) {
  digitalWrite(GREEN_LED, LOW);     // first turn all LEDs off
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

// Decides the fan speed (%) from the status level
// green -> off, yellow -> medium, red -> full. Emergency button -> always off.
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

// Sets the fan speed from 0 to 100 % (PWM on the L293D Enable pin)
void setFanSpeed(int percent) {
  int pwm = map(percent, 0, 100, 0, 255);   // analogWrite uses 0-255
  analogWrite(MOTOR_EN, pwm);
}

// NEW: beep-beep-beep while the alarm is active, silence otherwise (no delay())
void updateBuzzer() {
  if (!alarmActive) {
    digitalWrite(BUZZER_PIN, LOW);
    buzzerOn = false;
    return;
  }

  unsigned long waitTime;
  if (buzzerOn) {
    waitTime = BEEP_ON;
  } else {
    waitTime = BEEP_OFF;
  }

  if (millis() - lastBeepChange >= waitTime) {
    lastBeepChange = millis();
    buzzerOn = !buzzerOn;              // switch: on -> off, off -> on
    digitalWrite(BUZZER_PIN, buzzerOn ? HIGH : LOW);
  }
}

// Reads a command from Node-RED, for example "WARM:25" or "HOT:28",
// and changes the temperature limit
void readCommand() {
  if (Serial.available() > 0) {                      // has something arrived?
    String command = Serial.readStringUntil('\n');  // read the whole line
    command.trim();                                  // remove spaces and \r

    if (command.startsWith("WARM:")) {
      warmTemp = command.substring(5).toFloat();     // text after "WARM:" -> number
    } else if (command.startsWith("HOT:")) {
      hotTemp = command.substring(4).toFloat();      // text after "HOT:" -> number
    }
  }
}

// Sends all data in one line:
// RAW:512;CPU:22.0;AMB:21.0;HUM:45;LOAD:75;BTN:0;CASE:0;FAN:70;ALARM:0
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
  Serial.print(fanPercent);          // changed: print instead of println
  Serial.print(";ALARM:");           // NEW
  Serial.println(alarmActive ? 1 : 0);   // NEW: println goes at the very end
}