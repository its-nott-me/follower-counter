# Split-flap bench build

**Multi-digit testing:** [Wire the chain and run test N](MULTI-DIGIT.md).

Use one ESP for the whole display. Fit one STM32F103C8 Blue Pill per drum. Flash **all** boards with this revision. Old sketches used incompatible baud rates, addresses and replies. Both ESP sketch folders include the same controller. Both STM32 sketch folders include the same digit firmware. The unrelated executable in stm32_slave is unnecessary.

## Circuit for one digit

Use short point-to-point 3.3 V UART wires with common ground. This harness is not an RS-485 bus. No transceivers, shared TX lines or termination resistors are used.

~~~text
                      ONE DIGIT  /  repeat for each position

 Controller       STM32F103C8                      Next digit
 TX ------------> PA10     PA2 ------------------> PA10
 RX <------------ PA9      PA3 <------------------ PA9
                  PB0 <----+---- OUT  A3144  VCC ----+---- +5 V
                           |             GND         |
                          4k7             |        100 nF
                           |              |          |
                         +3V3            GND        GND

                          ULN2003A                  Unipolar motor
                  PA0 --> IN1    OUT1 -------------- winding A --+
                  PA1 --> IN2    OUT2 -------------- winding B --+
                  PA4 --> IN3    OUT3 -------------- winding C --+
                  PA5 --> IN4    OUT4 -------------- winding D --+
                   GND -- E       COM ---+-----------------------+ common
                                         |
 Motor supply + -- fuse -- polarity -----+-----+------+
                          protection     VM    |      |
                                            100 nF  + 220 uF
                                               |      |
 Motor supply - -------------------------------+------+---- GND
~~~

Power both MCU boards through their specified supply inputs. The diagram omits their onboard regulators and programming connections. The sensor supply is independent of VM unless the motor also uses a suitable regulated 5 V rail.

| From | To |
| --- | --- |
| NodeMCU D1 (GPIO5) or classic ESP32 WROOM GPIO17 TX | First PA10 RX |
| NodeMCU D2 (GPIO4) or classic ESP32 WROOM GPIO16 RX | First PA9 TX |
| Each PA2 TX | Next PA10 RX |
| Each PA3 RX | Next PA9 TX |
| PA0, PA1, PA4, PA5 in order | ULN2003A IN1–4 (pins 1–4) |
| ULN OUT1–4 (16,15,14,13) | Four unipolar coil ends in electrical phase order |
| ULN emitter (8) | Power ground |
| ULN COM (9) and motor common | Fused motor positive rail VM |
| Bare A3144 supply and ground | Regulated 5 V and ground, 100 nF at sensor |
| Bare A3144 open collector | PB0 with 4.7 kΩ pull-up to **3.3 V** |
| All grounds | Common return, motor current routed back to supply separately from sensor wiring |

Check the package drawing before wiring. Remove any breakout pull-up to 5 V or use a level shifter. Verify PB0 swings between ground and 3.3 V before connection. Add 10 kΩ pull-ups to local 3.3 V on otherwise floating UART receivers, especially the last PA3. Leave PA13/PA14 free for SWD. Avoid connecting a USB UART to PA9/PA10 while the chain is attached.

References: [Allegro 3141–3144](https://html.datasheetq.com/pdf-html/119222/Allegro/2page/A3144EU.html) and [TI ULN2003A](https://www.ti.com/lit/ds/symlink/uln2003a.pdf).

### Power and connectors

* Identify the exact 24BY-J48 or 28BYJ-48 variant, voltage, coil resistance and common lead first. Verify unipolar windings. A four-wire bipolar motor needs a different driver. Check coil current and ULN dissipation under two-phase load, including driver voltage drop.
* Power logic from its rated regulated inputs. Never feed VM into GPIO or draw motor power from the MCU regulator. Start on a current-limited supply. Fit a fuse, reverse-polarity protection, 100 nF ceramic and local bulk capacitance (start with 220 µF rated above VM) near each driver.
* All drums can calibrate simultaneously. Budget at least two active coil currents per drum plus logic, regulator losses and margin. Measure peak current and droop at the last module. Rate the first connector and return for the full downstream load.
* Suggested keyed pogo contacts in mating order are GND, VM, regulated 5 V, downstream TX, upstream RX. Mirror the mating face so outputs meet inputs. Verify continuity and polarity unpowered. Keep exposed power contacts protected. Power off before reconfiguration. Discovery cannot protect against shorts or backfeeding. Test connector magnets for false Hall triggers.

## Build

Use Arduino CLI with STMicroelectronics STM32 2.11.0, ESP8266 3.1.2 or Espressif ESP32 3.0.5. From repository root run the digit command and one controller command.

~~~powershell
arduino-cli compile --libraries hardware/libraries -b STMicroelectronics:stm32:GenF1:pnum=BLUEPILL_F103C8 hardware/stm32
arduino-cli compile --libraries hardware/libraries -b esp8266:esp8266:nodemcuv2 hardware/esp8266_master
arduino-cli compile --libraries hardware/libraries -b esp32:esp32:esp32 hardware/esp
~~~

This workspace has a local CLI and board cores under the ignored build directory. To use them with the commands above, run these lines in the same PowerShell session first.

~~~powershell
$env:ARDUINO_DIRECTORIES_DATA = "$PWD/build/data"
$env:Path = "$PWD/build/cli;$env:Path"
~~~

For Arduino IDE, install the Flap folder under the sketchbook libraries directory and restart the IDE. Keep that copy synchronized. Use ST-Link SWD for the Blue Pill. Select a classic ESP32 board with GPIO16/17 available or a NodeMCU. No per-position build flags are needed.

## Commissioning

1. Start uncoupled from the flaps. Mark the shaft. Connect only one digit. Power up prepared for **immediate motion**. Check the half-step order advances smoothly in the flap release direction. If necessary change reverse in Drum.h before coupling. Do not force a split flap backwards.
2. Open the ESP console at 115200 baud with newline. Send stop and wait until the motor is off. Run status with a magnet near the sensor, then again with it removed. Check for hall=active and hall=clear respectively. If stuck, check orientation, pull-up and supply. Place one magnet on the drum. Confirm the sensor goes low once per turn for at least three half steps and releases between turns. The firmware first clears an active sensor, finds the leading edge and measures the next revolution. The default accepted range is 1500–5000 half steps, with 2.5 ms per step. Tune minTurn, maxTurn and intervalUs to the measured assembly. Narrow the limits once known.
3. Send cal to start calibration and status to inspect it. Expect #1 ready digit=0 and a repeatable turn count after up to about 26 seconds. PC13 blinks slowly during motion, fast on faults and stays lit at rest on active-low boards. Missing or implausible edges release the coils and inhibit digit commands. Fix the cause, then send cal. Use home to seek the index using the cached period. Power cycling recalibrates.
4. Align the detected edge just before the center of zero. Set zeroOffset to the additional forward half steps required and reflash. Adjust the magnet if the offset exceeds the allowed range. The drum must hold its position without energized coils. Test 0 through 9, then 0 and repeated 9 to 1 moves. Compare the physical flap against each reading over multiple turns. Only the index is sensed. Other positions are inferred from steps.
5. Send stop to release reachable motors and invalidate position. Use home or cal to recover. This is a software command with serial and possible HTTP delays. Use a physical motor power disconnect for emergency stopping.
6. With power off add the tens digit after units. Test 42 then 7 (07), and 100 (overflow, no new move). The last requested number is retried when enough modules are present. A shorter chain can also mean a broken link. Check status after changes.

## Protocol

9600 8N1. Eight bytes per frame: AA, sequence, command, one-based position, state, value low, value high, CRC-8 (polynomial 07, initial 0, no reflection or final XOR, covers first seven bytes). Responses set bit 7 of command. Discovery starts at 1. Each board adopts its position, replies, then increments the position downstream. The 17th response flags excess capacity. Discovery packs the digit into the high state nibble (15 when unknown), motion state into the low nibble and measured period into the low 15 bits of value. Bit 15 is the live Hall reading (1 for magnet detected). Other replies carry state and last settled digit. See Flap.h for codes. Acknowledgement accepts a command. Subsequent scans verify completion. A failed link can produce a partial update until recovery.

## Optional follower feed

Default builds work offline. For an isolated, trusted bench LAN install ArduinoJson 7.4.2 and copy libraries/Flap/LocalConfig.example.h to LocalConfig.h alongside it. Edit the copy, use the same device secret as the server and rebuild the ESP. Set the server JWT_SECRET and DEVICE_SECRET. The ESP registers at /setup and polls /data with capacity about once per minute. Use the updated server.js. Invalid counts leave the previous request intact. The server logs entry into overflow and records capacity in memory. Manual numbers, stop, home and cal pause polling. Send auto to resume. HTTP sends credentials in cleartext. Use authenticated TLS before deployment on an untrusted network. Never commit credentials or firmware binaries containing them.

## Host tests

~~~powershell
New-Item -ItemType Directory -Force build
g++ -std=c++11 -Wall -Wextra -Ihardware/libraries/Flap hardware/tests/test.cpp -o build/test.exe
build/test.exe
g++ -std=c++11 -Wall -Wextra -Ihardware/tests/mock -Ihardware/libraries/Flap hardware/tests/chain.cpp -o build/chain.exe
build/chain.exe
~~~



