# BDPM - Bench DC power monitor

## Project description

This is a DC power monitor, featuring an INA219 current/voltage monitor IC. It features a 16x2 LCD display with i2c backpack (PCF8574AT) and an ESP32-C6 Super Mini Wi-Fi board.

Screen shows current, voltage, power and environment temperature + humidity (from an external DHT11 sensor).

Important initial concept: this INA219 chip is a high-side one. It means that its “VIN+” pin has to be connected straight to your power supply “+” pole. Then its “VIN-” pin goes to the load you want to measure. Look at the diagram I made below.

![how-to-connect-it.png](how-to-connect-it.png)

‌

![20261221_170655.jpg](20261221_170655.jpg)

So its limits are: 3.2 A max, since its internal shunt resistor is 0.1 Ohm and its max reading voltage range is +/- 320 mV. Also its maximum reading voltage 26 Vdc.

For step size, in terms of current at gain PGA “/8”, the INA219 can read steps of around 78 uV. That means 320 mV divided by 4096 (12 bit AD resolution). In 3.2 A it means steps of 0.78 mA.

Regarding voltage readings, datasheet says 4 mV per step. Calculating it by myself, dividing its maximum allowed voltage (26 V) by 4096 (12 bit resolution), one gets 6.3 mV.

Those two figures (0.78 mA and 6.3 mV) would get you a power measurement step of 4.9 uW. But INA219’s datasheet states that its power measurement resolution is 20 * 0.78 mA, so around 15.6 mW.

That means that for example for 3.3V and 4.72 mA you are dangerously close to the component’s resolution/step. So my recommendation is to not mess with sub-couple-dozen-miliamps currents.

The figures above are all from the INA219 datasheet: [https://www.ti.com/lit/ds/symlink/ina219.pdf](https://www.ti.com/lit/ds/symlink/ina219.pdf "‌")

![20261222_220912.jpg](20261222_220912.jpg)

## Necessary materials and software

- Arduino IDE (I am using version 2.3.11)
- ESP32 board. Virtually any one will do, but I am using the ESP32-C6 Super Mini I bought on Aliexpress.
- 16x2 LCD display with PCF8574AT i2c backpack.
- INA219 power meter board.
- DHT11 temperature and humidity sensor

## Schematic diagram and assembly

![Energy-meter-INA219-ESP32-16x2LCD-schematic-diagram.png](Energy-meter-INA219-ESP32-16x2LCD-schematic-diagram.png)

**!Important:** I had to make a little modification to the “LCD display + PCF8574 backpack”. Since the LCD needs 5V but the i2c works at 3V3, I had to modify the PCF8574 circuit. Following this backpack schematics [https://einstronic.com/product/pcf8574-i2c-backpack-module/](https://einstronic.com/product/pcf8574-i2c-backpack-module/ "smartCard-inline")  I removed R3 and R4 from the circuit, then supplied the LCD with 5V.

Those two resistors are the i2c pull up circuit, but since the INA219 already has those, they are not needed in duplicate. That allows us to supply the LCD with the necessary 5V and the rest of the circuit with 3V3.

![20261221_003232.jpg](20261221_003232.jpg)

Pinout:

- i2c SDA GPIO 19 (green wire)
- i2c SCL GPIO 20 (blue wire)
- GPIO 18 for DHT11 temperature sensor  [https://www.mouser.com/datasheet/2/758/DHT11-Technical-Data-Sheet-Translated-Version-1143054.pdf](https://www.mouser.com/datasheet/2/758/DHT11-Technical-Data-Sheet-Translated-Version-1143054.pdf "‌")
- Push button (NO) on GPIO 14, with internal ESP32-C6 ull up (activates LOW).
- 3V3 for INA219 sensor and DHT11. That is the third pin on the right side from top to bottom, according to here [https://www.espboards.dev/esp32/esp32-c6-super-mini/](https://www.espboards.dev/esp32/esp32-c6-super-mini/ "smartCard-inline")
- 5V for the LCD display
- GND for the same peripherals cited above. That is the second pin from top to bottom to the right side.

Interesting detail: in some ESP32 boards the pin functions are configurable (e.g i2c, SPI, i2s). It is the case of the ESP32-C6 Super Mini I am using. I randomly choose GPIO’s 19 and 20 for i2c, just because they are not “loose” in the midle of other pins. They are both right beside the 3V3 and GND pins.

Another detail (see picture below): this sensor is a high-side one, meaning it interrupts the (+) wire to read current. In order to read voltage as well (if you need that), it needs to share its GND with the circuit being measured.

My solution to that was to solder a wire to the board’s back plane (GND plane) and connect it to the load’s GND.

![20261220_234844.jpg](20261220_234844.jpg)

DHT11 temperature and humidity sensor needs an external 4.7k Ohm pull-up resistor. That sits in between its 3V3 and signal pins.

## Firmware

Arduino IDE libraries:

- Adafruit\_INA219.h and LiquidCrystal\_I2C.h, installed from within the software.
- DHT sensor library from Adafruit

Apparently the classic OneWire library does not work on these newer ESP32-C6. You may have to completely remove (rename does not work) the whole “onewire” folder from

```
C:\Users\YourUserName\Documents\Arduino\libraries
```

then in the Arduino IDE you have to update the “OneWireNG” library. Finally add this to the sketch and you are good to go:

```
#include <OneWire.h>
```

I had thinkered with INA219 and ESP32 before, here [https://github.com/FritzenLab/INA219-current-measurement-chip](https://github.com/FritzenLab/INA219-current-measurement-chip "smartCard-inline")

I configured the ESP32 timer interrupt for 1 uS. I then do 10,000 counts to get to 10 mS each “tick”. My INA219 is read every 10 mS and the display is updated every 300 mS:

```
volatile const unsigned long displayTiming = 30; // 30 x 10 mS
```

In 12/25/2026 I added two functionalities:

- Energy is now calculated always “up” (in mWh/Wh), regardless whether current is sourced or sank.
- If the system goes out of power and comes back, the “testing/recording” state is preserved, as well as the energy value (in three minutes chunks). That means that in case of a power outage, you lose maximum three minutes of data.

## Software

I made a custom Android APP for this project, the first version is saved on this repository. It is for now “side installed” on Android.

No other external software was used for this project, only Arduino IDE for desktop.

## Building details

The INA219 breakout board i2c address is 0x40, according to here [https://whatibroke.com/2019/08/10/change-i2c-address-of-ina219/](https://whatibroke.com/2019/08/10/change-i2c-address-of-ina219/ "smartCard-inline")  .

I2C LCD address is 0x3D according to this reference [https://c2.staticflickr.com/8/7686/27213549344\_0984806d57\_o.jpg](https://c2.staticflickr.com/8/7686/27213549344_0984806d57_o.jpg "‌") .

I put the project in a plastic box/food container with a lid. Luckly the ESP32-C6 Super Mini USB pins are extensible, meaning I don’t need to plug an USB-C cable directly into the board for programming.

I can instead extend pins GPIO 12 and 13 to an external micro-USB connector (that’s what I had in hand right now):

- GPIO12 (USB_D−): Data minus (green wire)
- GPIO13 (USB_D+): Data plus (blue wire)
- Vbus: Super Mini board’s 5V pin
- GND: Super Mini board’s GND

![20261222_220848.jpg](20261222_220848.jpg)

## Testing details

If you don’t see anything on screen (everything dark or bright), adjust (rotate) the small potentiometer in the back of the LCD display backpack.

I used a 5V USB power supply and two 620 Ohm resistors in parallel. That divides up to 310 Ohm, so in 5V I expect 16,12 mA. The image below shows the real test, 4.85V and 15.64 mA. That calculates exactly to 310 Ohm.

![20261221_000928.jpg](20261221_000928.jpg)

Second test, held in 12/22/2026: I observed the battery current of this project [https://github.com/clovisf/Binary_thermometer_v2](https://github.com/clovisf/Binary_thermometer_v2 "smartCard-inline") . I was obtaining around 200-300 mA, what proves to be dangerous to a 160 mAh LiPo batttery.

The charger’s (TP4056) Rprog was 1k Ohm, but it is now 16k4 Ohm (2 * 8k2 Ohm). That allows for a safe battery charging current of 0.5C.

## References

This is something similar (you can get other ideas from): [https://www.instructables.com/INA219-Arduino-Based-Wattmeter/](https://www.instructables.com/INA219-Arduino-Based-Wattmeter/ "smartCard-inline")

---

## License

This project is provided for educational and personal use.

If you use or adapt it, a reference is always appreciated.

## Author

**Clóvis Fritzen**
[Linkedin](https://www.linkedin.com/in/clovis-fritzen-5a841220/)
