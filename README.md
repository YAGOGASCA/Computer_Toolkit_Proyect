# CoolCore – CPU Cooling Simulator

Arduino + Node-RED dashboard – Computer Toolkit project

## Concept
CoolCore is a small model of a computer processor that heats up and cools itself down, just like a real PC. A thermistor acts as the CPU temperature sensor and a DHT11 measures the room. When the CPU gets warm, a fan turns on, and it runs faster when the CPU gets hot. Three LEDs (green, yellow, red) show the heat level on the object itself. The user can simulate CPU load with a potentiometer, stop the fan with an emergency button and the system detects when the case is opened.
It is made for students and PC enthusiasts who want to understand cooling. The dashboard works like PC monitoring software: it shows the live temperatures, the CPU load and the fan speed, keeps statistics such as the minimum, maximum and average CPU temperature and how many times the CPU overheated, and lets the user change the temperature limits.
## Tier
Tier 2
- [x] Clear creative concept
- [x] At least 2 different sensors
- [x] At least 1 output/actuator reacting to sensor data
- [x] Arduino sends data over serial
- [x] Node-RED validates messages with regex; malformed messages ignored
- [x] Real-time dashboard with chart and gauge
- [x] At least 2 live statistics
- [x] At least 1 threshold alert
- [x] Analog sensor: raw value (0–1023) + converted value + explanation
- [x] Clean, commented Arduino code with functions
- [x] At least 3 input components, 1 not used in class
- [x] Two-way communication: at least 2 dashboard controls
- [x] Adjustable thresholds from the dashboard
- [x] At least 2 advanced statistics + reset button
- [x] At least 2 dashboard pages/tabs
- [x] Custom HTML/CSS in a template node

## Components
- Arduino UNO
- Thermistor + 10 kΩ resistor → CPU temperature (A0)
- DHT11 module → room temperature and humidity (D2)
- Potentiometer → simulated CPU load (A1)
- Push button → emergency stop (D7)
- Tilt switch → case open detection (D3)
- 3 LEDs (green, yellow, red) + 220 Ω resistors → temperature status (A2, A3, A4)
- DC motor with fan blade + L293D driver → cooling fan (D4, D5)
- Power supply module + 9 V battery → separate power for the motor

## How CoolCore reacts
The status is the worst of the CPU temperature and the CPU load:
- Green: below 23 °C and load below 50 % → fan off, no alarm
- Yellow: 23–25 °C or load from 50 % → fan at 70 %
- Red: 25 °C or more, or load at 95 % or more → fan at 100 % and beeping alarm
- Case open (tilt switch): beeping alarm
- Emergency button: the fan stops immediately
- The temperature limits can be changed from the Settings tab of the dashboard.

## Thermistor conversion
The Arduino's 10-bit ADC turns the voltage on A0 into a raw value from 0 to 1023.

I measured two calibration points (room temperature and holding the thermistor between my fingers) and convert the raw value to °C with a straight line between these two points: I calculate how many degrees one raw step is worth and add that to the room temperature. The dashboard shows the raw value next to the °C value.

## Serial message format
Arduino → Node-RED, one line every 2 seconds:
`RAW:512;CPU:18.0;AMB:18.0;HUM:45;LOAD:30;BTN:0;CASE:0;FAN:0;ALARM:0`

- ALARM: buzzer alarm (1 = beeping, 0 = silent)
- RAW: thermistor raw value (0–1023)
- CPU: CPU temperature in °C (thermistor)
- AMB: room temperature in °C (DHT11)
- HUM: room humidity in % (DHT11)
- LOAD: simulated CPU load in % (potentiometer)
- BTN: emergency button (1 = pressed, 0 = not pressed)
- CASE: case open (1 = open, 0 = closed)
- FAN: fan speed in % (0 = off, 70 = medium, 100 = full)

If the DHT11 reading fails, the Arduino sends `ERROR:DHT` instead.

## Node-RED → Arduino: 

- `WARM:25` – sets the temperature where the status turns yellow
- `HOT:28` – sets the temperature where the status turns red (also used by the overheat count)

The Arduino reads the command with `readCommand()`: it checks if the line starts
with `WARM:` or `HOT:` and turns the text after it into a number.
After a restart the Arduino goes back to the safe defaults .

## Live statistics
Shown in the **Statistics** tab of the dashboard (function node `Statistics`).
The values are saved in the node context, so the node remembers them between messages.
- **Minimum CPU** and **Maximum CPU** temperature
- **Average CPU** temperature: sum of all readings / number of readings
- **Overheat count**: +1 every time the CPU goes from below 22 °C to 22 °C or more
- **Reset statistics** button: sets everything back to zero

## How to run
### 1. Hardware
- Connect the components as shown in the Components list above (pins) and the photos in `docs/`.
- Plug the power supply module into the breadboard (set to 5 V) and connect the 9 V battery to it.
The motor is powered by this module, not by the Arduino. The module's GND is connected to the Arduino's GND.

- Connect the Arduino UNO to the laptop with the USB cable.
- Turn on the power supply module before testing the fan.

### 2. Arduino
1. Install the Arduino IDE.
2. Install these libraries in Tools → Manage Libraries:
   - DHT sensor library (Adafruit)
   - Adafruit Unified Sensor
3. Open `arduino/CPU_COOLER_CODE/CPU_COOLER_CODE.ino`.
4. Select the board: Tools → Board → Arduino Uno.
5. Select the port: Tools → Port → COMx (the port that appears when the Arduino is plugged in).
6. Click Upload.
7. Optional check: open the Serial Monitor at 9600 baud. A line like this appears every 2 seconds:
   `RAW:512;CPU:22.0;AMB:21.0;HUM:45;LOAD:75;BTN:0;CASE:0;FAN:70;ALARM:0`

### 3. Node-RED
1. Install Node.js and Node-RED, then start it with node-red in a terminal.

2. Open the editor at http://localhost:1880

3. Install these nodes in ☰ → Manage palette → Install:

   - node-red-node-serialport – reads the Arduino over USB
   - node-red-dashboard – the dashboard

4. Import the flow: ☰ → Import → select node-red/flows.json.

5. Close the Arduino Serial Monitor (the port can only be used by one program).

6. Open the serial in node and choose the Arduino's COM port (9600 baud).

7. Click Deploy and open the dashboard at http://localhost:1880/ui


## Node-RED flow

1. serial in – receives one line every 2 seconds (split on \n).

2. Validate and parse (function) – checks every line with a regex. Malformed lines and ERROR:DHT are ignored with a warning. A raw value above 1023 is also rejected (impossible for a 10-bit ADC). Valid lines become an object: { raw, cpu, amb, hum, load, btn, caseOpen, fan, alarm }.

3. Split for widgets (function) – sends each value to its own widget (8 outputs).

4. Monitor tab
   - Gauges: CPU temperature, room temperature, humidity, CPU load, fan speed (colours change at the same thresholds as the LEDs)

   - Line chart: CPU vs room temperature (last 5 minutes)

   - Raw thermistor value next to the converted °C value

   - Threshold alert: status text shows a green "All OK" or a blinking red "ALARM" when the CPU is too hot or the case is open

5. Custom CSS (template node in the site <head>) – dark "PC monitoring" style with glowing cards, a gradient top bar and coloured status text.

6. Statistics tab – function `Statistics`: min, max, average, overheat count and a reset button.

7. Settings tab – two sliders → functions `Make WARM command` / `Make HOT command` → serial out to the Arduino.

## Process & reflection
When I started this project I honestly didn't know much about Arduino. I just had the idea of making something that works like the cooling of a real computer, and I went step by step from there.

I began with one sensor at a time. I tested each part on its own first, and only when it worked did I add it to the main project. That helped a lot, because when something went wrong I knew exactly where to look.

The hardest part was the fan. It took me a long time to get it spinning. First I used the wrong chip, then the power kept switching off, and in the end the problem was just a couple of wires that weren't connected the way they should be. It was frustrating, but when it finally worked it felt really good.

I also learned that real parts don't always behave like the theory says. For example, the knob I use for the CPU load never reaches the very end, so I had to adjust the limit to make the red light turn on.

If I did it again, I would keep things simpler from the start and plan the wiring better, because my breadboard got really full. But overall I'm happy with the result, and I understand much better now how a computer keeps itself cool.

## Sources & tools
- Claude (AI assistant) – used for planning and explanations

## Demo video
The demo video is submitted on Canvas.