
// INA219 sensor reference https://github.com/FritzenLab/INA219-current-measurement-chip
// and: https://www.makerhero.com/blog/medindo-corrente-e-tensao-modulo-ina219/
#include <Wire.h>
#include <Adafruit_INA219.h>
#include <LiquidCrystal_I2C.h>
Adafruit_INA219 ina219;
LiquidCrystal_I2C lcd(0x3D,16,2);  // set the LCD address to 0x3D for a 16 chars and 2 line display
#define LED_PIN 15

volatile float shuntvoltage = 0.0;
volatile float busvoltage = 0.0;
volatile float current_mA = 0.0;
volatile float loadvoltage = 0.0;
volatile float power_mW = 0.0;
unsigned long ledTiming = 20;
volatile float smoothCurrent = 0.0;
volatile float smoothVoltage = 0.0;
volatile float smoothPower = 0.0;
volatile bool allowReadSensors = false;
volatile unsigned long ledBlink = 0;
volatile unsigned long updateDisplayCounter = 0;
volatile bool ledStatus = false;
volatile const unsigned long displayTiming = 30; // 30 x 10 mS

class MovingAverage {
  private:
    int _numReadings;
    float *_readings;
    int _readIndex = 0;
    float _total = 0.0;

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
      _total -= _readings[_readIndex];
      _readings[_readIndex] = newValue;
      _total += newValue;
      _readIndex++;
      if (_readIndex >= _numReadings) _readIndex = 0;
      return _total / (float)_numReadings;
    }
};

MovingAverage currentFunction(5);
MovingAverage voltageFunction(5);

hw_timer_t *timer0 = NULL;

void IRAM_ATTR onTimer() {
  ledBlink++;
  allowReadSensors = true;
  updateDisplayCounter++;
}

void setup() {
  pinMode(LED_PIN, OUTPUT);

  timer0 = timerBegin(1000000);           // 1 MHz (1 tick = 1 µs)
  timerAttachInterrupt(timer0, &onTimer);
  timerAlarm(timer0, 10000, true, 0);    // 10.000 µs = 10 ms, auto-reload

  Wire.begin(19, 20);   // SDA = GPIO19, SCL = GPIO20

  if (!ina219.begin()) {
    delay(10);
    ina219.begin();    
  }
  lcd.init();
  lcd.clear();         
  lcd.backlight(); // Make sure backlight is on
}
void loop() {
  if (ledBlink >= ledTiming) {
    ledBlink = 0;
    ledStatus = !ledStatus;
    digitalWrite(LED_PIN, ledStatus);
  }
  readSensor();
  updateDisplay();
}
void readSensor(){
  if(allowReadSensors == true){
    allowReadSensors = false;

    shuntvoltage = ina219.getShuntVoltage_mV();
    busvoltage = ina219.getBusVoltage_V();
    current_mA = ina219.getCurrent_mA();
    power_mW = ina219.getPower_mW();
    loadvoltage = busvoltage + (shuntvoltage / 1000);
    
    smoothCurrent = currentFunction.update(current_mA);
    smoothVoltage = voltageFunction.update(busvoltage);
    smoothPower = smoothCurrent * smoothVoltage;
  }
  
}
void updateDisplay(){
  if(updateDisplayCounter >= displayTiming){
    updateDisplayCounter = 0;

    lcd.clear();
    lcd.setCursor(0,0);   //Set cursor to character 2 on line 0
    lcd.print("V:");
    lcd.setCursor(3, 0); // Set cursor to character 3 on line 0
    lcd.print(smoothVoltage);
    lcd.setCursor(0,1);   //Set cursor to character 0 on line 1
    lcd.print("I:");
    lcd.setCursor(3, 1); // Set cursor to character 3 on line 1
    lcd.print(smoothCurrent);

  }
}