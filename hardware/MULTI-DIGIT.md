# Multi-digit bench test

Flash **the same STM32 image to every digit** and one matching controller image. The offline builds require no credentials. This release changes the wire protocol. Reflash older modules before testing.

| Board | Offline firmware in the build package |
| --- | --- |
| Blue Pill STM32F103C8 | stm32/stm32.ino.hex via ST-Link SWD |
| ESP8266 NodeMCU v2 | esp8266/esp8266_master.ino.bin at 0x0 |
| Classic ESP32 Dev Module with GPIO16/17 free | esp32/esp.ino.merged.bin at 0x0 |

Use the image for your exact board. The merged ESP32 file includes the bootloader and partition table. Back up existing firmware and data before programming. See README.md for motor wiring, sensor polarity and source builds.

## Wire from right to left

Front view of four digits displaying 1234

~~~text
    [ #4 ]       [ #3 ]       [ #2 ]       [ #1 ]       [ ESP ]
       1            2            3            4
   thousands     hundreds       tens        units
       <------------- commands ---------------------------
       ---------------- replies -------------------------->
~~~

| Wire | Controller to #1 | #1 to #2, then repeat for each pair |
| --- | --- | --- |
| Commands | ESP32 GPIO17 or NodeMCU D1 → PA10 | PA2 on nearer board → PA10 on farther board |
| Replies | ESP32 GPIO16 or NodeMCU D2 ← PA9 | PA3 on nearer board ← PA9 on farther board |
| Reference | GND to GND | GND to GND |

Each board needs its own driver, motor, sensor and magnet. Leave the last PA2 unconnected and pull its PA3 up to local 3.3 V with 10 kΩ. Keep the UART links short. Never tie all the TX pins together.

**Expect simultaneous motion at startup and during this test.** Size the motor supply for up to two energized windings per module at once. For N identical modules budget at least 2 × N × measured coil current on VM plus margin. Include logic and conversion losses if the supplies share a source. For the first multi-digit test use separately fused power branches with common ground to avoid routing all motor current through unverified pogo pins. Check supply droop at the farthest module during the all-nine rollover. Power down to change wiring. Keep a physical motor power disconnect accessible.

## Run from USB serial at 115200 baud with newline

1. Start with the intended number of modules connected. Let all drums home. Send **status**. Confirm one ready line per drum, numbered from the right. Each reports its own measured half steps per turn. If one is missing, check its power and both UART directions at the last working link.
2. Send **test 4** for four digits, **test 2** for two, or substitute the actual count from 2 to 16. No pattern is sent if the detected count differs. The test pauses automatic polling. Each step has a 60-second deadline including time spent waiting for the chain. Timeout prints TEST FAILED and sends a stop to reachable modules.
3. Watch the flaps. For four digits the full sequence is **0000 → 0001 → 0010 → 0100 → 1000 → 1234 → 0999 → 1000 → 9999 → 0000**. For two digits it is **00 → 01 → 10 → 12 → 09 → 10 → 99 → 00**. The last transition exercises every Hall sensor together. Wait for TEST PASS. This confirms reported positions. Visually verify order, alignment and absence of skipped flaps. Only zero is physically sensed.
4. The expected width stays locked until reset or another width command. Send **42**, then **7**. Four digits should show 0042 then 0007. Send **10000** on four digits to check overflow. The previous display should remain. Send a valid number to clear the pending overflow.
5. For a non-destructive mismatch test send **width 5** on four modules, then **123**. Verify the controller holds the display. Send **width 4** then **123** to resume. Width commands clear pending requests. **width 0** restores automatic sizing. Manual numbers cancel the pattern sequence. **stop** cancels and de-energizes reachable drums. Send **home** or **cal** before restarting. Stop is not a hardware emergency stop.
6. To test recovery with a missing digit, power off and remove a module, restart, then request the original test width. Expect a width mismatch. Power off to restore the chain and rerun the test. Width settings are in RAM.

## How the update works

The ESP packs four digits per Stage frame, units in the low nibble of the first frame, with a common sequence and required width. Each module stores one target. Commit traverses the chain only if each addressed module has a matching target and is ready. Staged requests expire after one second. The last module returns the commit. Each digit delays its start by approximately 8.33 ms per remaining return hop, based on 80 bits per frame at 9600 baud. This coordinates starts. Drums with different distances or gearing finish independently.

A lost outbound commit prevents startup. A broken return path can produce a partial move. The controller verifies all reported digits after motion and retries the requested number once the full chain is ready. A failed or missing module blocks a test from passing. Test with the width locked if a disconnected tail must never be treated as a smaller display.
