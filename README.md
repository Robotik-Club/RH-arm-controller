# RH-arm-controller

CAN-Ansteuerung für den Rheon-Roboterarm des Robotik-Clubs. Der aktuelle Stand ist ein CubeMars AK45-10 im Servo-Modus am Arduino Leonardo mit MCP2515. Der Motor verwendet die CAN-ID `0x45` bei `1 Mbit/s`.

## Einstieg

- [Arduino-Sketch](arduino_leonardo/AK45_10_Servo/AK45_10_Servo.ino)
- [Aufbau und Bedienung](arduino_leonardo/README.md)
- [Verdrahtungsplan (PDF)](arduino_leonardo/Verdrahtungsplan_AK45-10.pdf)
- [Raspberry-Pi-Skripte aus den bisherigen CAN-Tests](raspi/CAN/)

## Arduino-Bibliothek

Der Leonardo-Sketch benötigt **autowp-mcp2515 1.3.1** (`mcp2515.h`). In der Arduino IDE im Bibliotheksverwalter nach `autowp-mcp2515` suchen und Version `1.3.1` auswählen. [Bibliotheksrelease](https://github.com/autowp/arduino-mcp2515/releases/tag/v1.3.1)

## Ausbau auf fünf Motoren

1. Eine zweite Achse ergänzen. CAN-ID, Motormodell, Betriebsmodus und Bewegungsgrenzen für jede Achse dokumentieren.
2. Sollwerte, Istpositionen und Fehler pro Achse verarbeiten. Jede neue Achse einzeln prüfen und danach mit den vorhandenen Achsen am gemeinsamen CAN-Bus testen.
3. Die übrigen Achsen nacheinander bis zum Vollausbau ergänzen. Die Python-GUI soll die Achsen über ihre jeweilige ID einzeln bedienen können.
