
// INA219 sensor reference https://github.com/FritzenLab/INA219-current-measurement-chip
// and: https://www.makerhero.com/blog/medindo-corrente-e-tensao-modulo-ina219/
// DHT11 sensor info https://fritzenlab.com.br/2026/01/14/sensor-dht11-com-esp32-s2-franzininho/
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Adafruit_INA219.h>
#include <LiquidCrystal_I2C.h>
#include "DHT.h"
#include <Preferences.h>
#include <math.h>

#define LED_PIN 15
#define DHTPIN 18      // Digital pin connected to the DHT sensor
#define DHTTYPE DHT11  // DHT 11
#define PushButtonPin 14 

const char* AP_SSID = "DC-Meter-C6";
const char* AP_PASS = "";

Adafruit_INA219 ina219;
LiquidCrystal_I2C lcd(0x3D, 16, 2);  // set the LCD address to 0x3D for a 16 chars and 2 line display
DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);
Preferences energyPrefs;

volatile float shuntvoltage = 0.0;
volatile float busvoltage = 0.0;
volatile float current_mA = 0.0;
volatile float loadvoltage = 0.0;
volatile float power_mW = 0.0;
volatile float temperature = 0.0;
volatile float humidity = 0.0;
unsigned long ledTiming = 20;
volatile float smoothCurrent = 0.0;
volatile float smoothVoltage = 0.0;
volatile float smoothPower = 0.0;
volatile float smoothTemp = 0.0;
volatile float smoothHum = 0.0;
volatile bool allowReadSensors = false;
volatile unsigned long ledBlink = 0;
volatile unsigned long updateDisplayCounter = 0;
volatile unsigned long temperatureCounter = 0;
volatile bool ledStatus = false;
volatile bool convertTemperature = false;
volatile const unsigned long displayTiming = 30;  // 30 x 10 mS
volatile int alternateShow = 0;
volatile bool showAsterisk = false;
const char* currentUnit = "mA";
const char* powerUnit = "mW";
const char* energyUnit = "mWh";
bool buttonStatus = false;
bool controlStatus = false;
double energy = 0.0;
double chargeEnergy = 0.0;
double dischargeEnergy = 0.0;
// Energy calculation variables
double previousPower = 0.0;
unsigned long previousMillis = 0;
bool energyFirstSample = false;
unsigned long sessionFinishedMillis = 0;
bool sessionFinishedPending = false;
const unsigned long sessionDisplayTime = 10000;

// Energy persistence variables
unsigned long lastEnergySave = 0;
const unsigned long energySaveInterval = 180000;
bool energyPrefsReady = false;

byte myAsterisk[] = {
  0x04,
  0x15,
  0x0A,
  0x04,
  0x0A,
  0x15,
  0x04,
  0x00
};

class MovingAverage {
  private:
    int _numReadings;
    float *_readings;
    int _readIndex = 0;
    float _total = 0.0;
    bool _initialized = false;

  public:
    int size() { return _numReadings; }
    MovingAverage(int size) {
      _numReadings = size;
      _readings = new float[_numReadings];
      for (int i = 0; i < _numReadings; i++) _readings[i] = 0.0;
    }

    ~MovingAverage() {
      delete[] _readings;
    }

    float update(float newValue) {
      if (!_initialized) {
        for (int i = 0; i < _numReadings; i++) {
          _readings[i] = newValue;
        }
        _total = newValue * _numReadings;
        _initialized = true;
        return newValue;
      }
      _total -= _readings[_readIndex];
      _readings[_readIndex] = newValue;
      _total += newValue;
      _readIndex++;
      if (_readIndex >= _numReadings) _readIndex = 0;
      return _total / (float)_numReadings;
    }
};

MovingAverage currentFunction(15);
MovingAverage voltageFunction(15);
MovingAverage powerFunction(15);
MovingAverage tempFunction(15);
MovingAverage humidityFunction(15);

hw_timer_t *timer0 = NULL;

void IRAM_ATTR onTimer() {
  ledBlink++;
  allowReadSensors = true;
  updateDisplayCounter++;
}

void handleTelemetry() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");

  String json = "{";
  json += "\"v\":" + String(smoothVoltage, 3) + ",";
  json += "\"i\":" + String(smoothCurrent, 2) + ",";
  json += "\"p\":" + String(smoothPower, 2) + ",";
  json += "\"t\":" + String(smoothTemp, 1) + ",";
  json += "\"h\":" + String(smoothHum, 1);
  json += "}";

  server.send(200, "application/json", json);
}

void setup() {
  pinMode(LED_PIN, OUTPUT);
  pinMode(PushButtonPin, INPUT_PULLUP);
  timer0 = timerBegin(1000000);        // 1 MHz (1 tick = 1 µs)
  timerAttachInterrupt(timer0, &onTimer);
  timerAlarm(timer0, 10000, true, 0);  // 10,000 µs = 10 ms, auto-reload

  Wire.begin(19, 20);  // SDA = GPIO19, SCL = GPIO20

  if (!ina219.begin()) {
    ina219.begin();
  }

  lcd.init();
  lcd.clear();
  lcd.backlight();
  lcd.createChar(1, myAsterisk);  // registered in slot 1

  dht.begin();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);

  server.on("/telemetry", handleTelemetry);
  server.begin();
  Serial.begin(115200);

  restoreEnergyState();
}

void loop() {
  server.handleClient();

  if (ledBlink >= ledTiming) {
    ledBlink = 0;
    ledStatus = !ledStatus;
    digitalWrite(LED_PIN, ledStatus);
  }
  buttonStatus = readPushButton();
  if (buttonStatus) {
    controlStatus = !controlStatus;
    if (controlStatus) {
      resetEnergy();
      sessionFinishedPending = false;
      Serial.println("RECORDING STARTED");
    } else {
      sessionFinishedMillis = millis();
      sessionFinishedPending = true;
      Serial.println("RECORDING STOPPED");
    }
    saveEnergyState();
  }
  if (controlStatus && millis() - lastEnergySave >= energySaveInterval) {
    saveEnergyState();
  }
  if (sessionFinishedPending && millis() - sessionFinishedMillis >= sessionDisplayTime) {
    saveEnergyState();
    resetEnergy();
    sessionFinishedPending = false;    
  }  

  readSensor();
  updateDisplay(controlStatus);
}

void readSensor() {
  if (allowReadSensors == true) {
    allowReadSensors = false;
    temperatureCounter++;
    if (temperatureCounter >= 500) {
      temperatureCounter = 0;
      convertTemperature = true;
    }

    shuntvoltage = ina219.getShuntVoltage_mV();
    busvoltage = ina219.getBusVoltage_V();
    current_mA = ina219.getCurrent_mA();
    power_mW = ina219.getPower_mW();
    loadvoltage = busvoltage + (shuntvoltage / 1000);

    smoothCurrent = currentFunction.update(current_mA);
    smoothVoltage = voltageFunction.update(busvoltage);
    //smoothPower = powerFunction.update(power_mW); // You could do this, but it has a much smaller resolution
    smoothPower = smoothVoltage * smoothCurrent; // Voltage and current straight from the INA219 gives us higher resolution power
    // Calculate energy using this new measurement
    energy = calculateEnergy(controlStatus);    
  }

  if (convertTemperature == true) {
    convertTemperature = false;
    temperature = dht.readTemperature();
    humidity = dht.readHumidity();
    if (isnan(temperature) || isnan(humidity)) {
      smoothTemp = 0.0;
      smoothHum = 0.0;
      return;
    } else {
      smoothTemp = tempFunction.update(temperature);
      smoothHum = humidityFunction.update(humidity);
    }
    alternateShow = (alternateShow == 0) ? 1 : 0;
  }
}

void updateDisplay(bool controlStatusAsterisk) {
  if (updateDisplayCounter >= displayTiming) {
    updateDisplayCounter = 0;

    char line[17];  // 16 columns + '\0'

    float displayCurrent = smoothCurrent;

    currentUnit = "mA";
    if (fabs(smoothCurrent) > 999.9) {
        displayCurrent /= 1000.0;
        currentUnit = "A";
    }
    float displayPower = smoothPower;
    powerUnit = "mW";
    if (fabs(smoothPower) > 999.9) {
        displayPower /= 1000.0;
        powerUnit = "W";
    }
    float displayEnergy = energy;
    if (energy < 1.0) {
        displayEnergy = energy * 1000.0;
        energyUnit = "mWh";
    } else {
        displayEnergy = energy;
        energyUnit = "Wh";
    }

    snprintf(line, sizeof(line), "%5.2fV %5.1f%s", smoothVoltage, displayCurrent, currentUnit);
    lcd.setCursor(0, 0);
    lcd.print(line);
    for (int i = strlen(line); i < 16; i++) {
      lcd.print(' ');
    }

    if(controlStatusAsterisk){
      showAsterisk = !showAsterisk;
    }else{
      showAsterisk = false;
    }
    
    
    if (alternateShow == 0) {
    snprintf(line, sizeof(line), "%c%5.0f%s %4.1f\xDF" "C",
             showAsterisk ? 0x01 : ' ',
             displayEnergy, energyUnit, smoothTemp);
    } else {
        snprintf(line, sizeof(line), "%c%5.0f%s%4.0f%c" "RH",
                showAsterisk ? 0x01 : ' ',
                displayPower, powerUnit, smoothHum, 0x25);
    }

    lcd.setCursor(0, 1);
    lcd.print(line);
    for (int i = strlen(line); i < 16; i++) {
      lcd.print(' ');
    }
  }
}
bool readPushButton() {
 static bool initialized = false;
 static bool lastReading = HIGH;
 static bool stableState = HIGH;
 static unsigned long lastDebounceTime = 0;

 bool reading = digitalRead(PushButtonPin);

 if (!initialized) {
  lastReading = reading;
  stableState = reading;
  lastDebounceTime = millis();
  initialized = true;
  return false;
 }

 if (reading != lastReading) {
  lastDebounceTime = millis();
 }

 if (millis() - lastDebounceTime > 50) {
  if (reading != stableState) {
   stableState = reading;
   if (stableState == LOW) {
    lastReading = reading;
    return true;
   }
  }
 }

 lastReading = reading;
 return false;
}
double calculateEnergy(bool controlStatus) {
  unsigned long now = millis();
  if (controlStatus) {
    // Ignore the first sample after START
    if (energyFirstSample) {
      previousPower = smoothPower;
      previousMillis = now;
      energyFirstSample = false;
      return energy;
    }
    double elapsedSeconds = (now - previousMillis) / 1000.0;
    double previousAbsPower = fabs(previousPower);
    double currentAbsPower = fabs(smoothPower);
    double averagePower = (previousAbsPower + currentAbsPower) / 2.0;
    energy += (averagePower / 1000.0) * elapsedSeconds / 3600.0;
    double previousChargePower = fmax(-previousPower, 0.0);
    double currentChargePower = fmax(-smoothPower, 0.0);
    double averageChargePower = (previousChargePower + currentChargePower) / 2.0;
    chargeEnergy += (averageChargePower / 1000.0) * elapsedSeconds / 3600.0;
    double previousDischargePower = fmax(previousPower, 0.0);
    double currentDischargePower = fmax(smoothPower, 0.0);
    double averageDischargePower = (previousDischargePower + currentDischargePower) / 2.0;
    dischargeEnergy += (averageDischargePower / 1000.0) * elapsedSeconds / 3600.0;
  }
  previousMillis = now;
  previousPower = smoothPower;
  return energy;
}
void resetEnergy() {
  energy = 0.0;
  chargeEnergy = 0.0;
  dischargeEnergy = 0.0;
  previousMillis = millis();
  previousPower = smoothPower;
  energyFirstSample = true;
}
void saveEnergyState() {
  if (!energyPrefsReady) return;
  energyPrefs.putDouble("energy", energy);
  energyPrefs.putDouble("charge", chargeEnergy);
  energyPrefs.putDouble("discharge", dischargeEnergy);
  energyPrefs.putBool("active", controlStatus);
  lastEnergySave = millis();
}
void restoreEnergyState() {
  energyPrefsReady = energyPrefs.begin("energy-meter", false);
  if (!energyPrefsReady) {
    Serial.println("ERROR: Could not open energy preferences");
    return;
  }
  energy = energyPrefs.getDouble("energy", 0.0);
  chargeEnergy = energyPrefs.getDouble("charge", 0.0);
  dischargeEnergy = energyPrefs.getDouble("discharge", 0.0);
  controlStatus = energyPrefs.getBool("active", false);
  sessionFinishedPending = false;
  energyFirstSample = controlStatus;
  previousMillis = millis();
  lastEnergySave = millis();
  if (controlStatus) {
    Serial.println("RECORDING RESUMED");
  }
}
