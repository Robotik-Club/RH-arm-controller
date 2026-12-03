# AK45-10 am Arduino Leonardo

[`AK45_10_Servo.ino`](AK45_10_Servo/AK45_10_Servo.ino) steuert den CubeMars AK45-10 mit **CAN-ID `0x45`** (dezimal 69). Der Treiber ist auf **Servo-Modus**, **1 Mbit/s CAN** und periodische Rückmeldung eingestellt. Die Rückmeldung kommt auf der erweiterten ID `0x2945`, Positionssollwerte gehen auf `0x0645`. [CubeMars-Treiberhandbuch, S. 43–44](https://www.cubemars.com/data/cms/202602/ak-series-driver-manual-v1-0-18-for-ak-2-0-robotic-actuator.pdf#page=43)

## Anschluss

Der [Verdrahtungsplan als PDF](Verdrahtungsplan_AK45-10.pdf) zeigt den ICSP-Stecker, die Modulversorgung und die CAN-Leitungen zum Motor.

| MCP2515-Modul | Arduino Leonardo |
| --- | --- |
| CS | D10 |
| SI | ICSP-Pin 4 (MOSI / COPI) |
| SO | ICSP-Pin 1 (MISO / CIPO) |
| SCK | ICSP-Pin 3 |
| GND | GND |
| VCC, VCC1 beim Joy-IT SBC-CAN01 | Beide auf 5 V |
| INT | Frei |

Der MCP2515 hat einen **16-MHz-Quarz**. Der Sketch verwendet **1 MHz SPI** für die Verbindung zwischen Leonardo und MCP2515. Am CAN-Bus werden H mit H und L mit L verbunden. Der Bus erhält je einen Abschluss an beiden Enden. [Leonardo-Pinout](https://docs.arduino.cc/resources/pinouts/A000057-full-pinout.pdf#page=3), [Joy-IT-Anschlussplan](https://www.joy-it.net/files/files/Produkte/SBC-CAN01/SBC-CAN01-Anschlussplan.pdf)

## Bedienung

In der Arduino IDE **Arduino AVR Boards → Arduino Leonardo** auswählen. Benötigt wird die Bibliothek **autowp-mcp2515 1.3.1** (`mcp2515.h`). Den seriellen Monitor auf **115200 Baud** stellen. [Arduino-Bibliothek autowp-mcp2515](https://github.com/autowp/arduino-mcp2515/releases/tag/v1.3.1)

| Eingabe | Funktion |
| --- | --- |
| `p` | Istwinkel und Motorfehler anzeigen |
| `+` | Vom zuletzt gemeldeten Istwinkel um die eingestellte Schrittweite vorwärts |
| `-` | Vom zuletzt gemeldeten Istwinkel um die eingestellte Schrittweite zurück |
| `?` | Hilfe und Status der CAN-Initialisierung |

`STEP_TENTHS_DEG` enthält die Schrittweite in Zehntelgrad. Mit dem aktuellen Wert `200` beträgt sie **20,0°**. Die Hilfe zeigt den eingestellten Wert automatisch an.

Für die erste Bewegung den Motor befestigen und den Abtrieb freihalten. Mit `p` die Rückmeldung prüfen und anschließend `+` oder `-` einmal senden. Der Sketch sendet einen Sollwert nur bei frischer Rückmeldung und Motorfehlercode `0`. Beim Start wartet er auf Eingaben.
