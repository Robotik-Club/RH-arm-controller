#include <SPI.h>
#include <mcp2515.h>

/*
 * CubeMars AK45-10 im Servo-Modus am Arduino Leonardo.
 * USB zum seriellen Monitor: 115200 Baud.
 * SPI zum MCP2515: 1 MHz, SCK/SI/SO am ICSP-Stecker und CS an D10.
 * CAN zum Motor: 1 Mbit/s, periodische Servo-Rückmeldung und Motor-ID 0x45.
 * Der 16-MHz-Quarz des MCP2515 bestimmt zusammen mit CNF1 bis CNF3 das CAN-Bittiming.
 * Die Bibliothek autowp-mcp2515 1.3.1 liefert die CAN-Frame- und Registerfunktionen.
 * Der Sketch liest laufend Rückmeldungen. Nur '+' und '-' fordern eine Bewegung an.
 */

// Verkabelung und Adresse des angeschlossenen Motors.
constexpr uint8_t CAN_CS = 10;
constexpr uint32_t SPI_CLOCK_HZ = 1000000;  // Bei 1 MHz waren die Registerlesungen stabil.
constexpr uint8_t MOTOR_ID = 0x45;          // Dezimal 69, aus der Servo-Rückmeldung erkannt.

// CubeMars kombiniert den Funktionscode mit der Motor-ID im niederwertigen Byte.
// 0x2945 ist die Status-ID, 0x0645 die ID für Position mit Drehzahl und Beschleunigung.
// CAN_EFF_FLAG teilt der Bibliothek mit, dass sie einen erweiterten 29-Bit-Frame verwendet.
constexpr uint32_t FEEDBACK_ID = CAN_EFF_FLAG | (0x29UL << 8) | MOTOR_ID;
constexpr uint32_t POSITION_COMMAND_ID = CAN_EFF_FLAG | (0x06UL << 8) | MOTOR_ID;
constexpr unsigned long FEEDBACK_TIMEOUT_MS = 500;  // Maximales Alter für einen neuen Sollwert.
constexpr int32_t STEP_TENTHS_DEG = 200;             // Zehntelgrad, also 20,0 Grad pro Tastendruck.
constexpr uint16_t SPEED_ERPM = 600;                  // Elektrische Umdrehungen pro Minute.
constexpr uint16_t ACCEL_ERPM_PER_SECOND = 2000;      // Änderung der elektrischen Drehzahl pro Sekunde.

// MCP2515-SPI-Befehle, Registeradressen und Bitmasken laut Datenblatt.
constexpr uint8_t READ_REGISTER = 0x03;
constexpr uint8_t MODIFY_REGISTER = 0x05;
constexpr uint8_t CAN_CTRL = 0x0F;
constexpr uint8_t FIRST_TIMING_REGISTER = 0x28;  // CNF3, gefolgt von CNF2 und CNF1
constexpr uint8_t TXB0_CTRL = 0x30;
constexpr uint8_t ONE_SHOT = 0x08;           // CANCTRL: ein Sendeversuch pro Frame.
constexpr uint8_t ABORT_TX = 0x10;           // CANCTRL: wartende Übertragungen abbrechen.
constexpr uint8_t TX_PENDING = 0x08;         // TXB0CTRL: Sendepuffer wartet auf Abschluss.
constexpr uint8_t TX_FAILURE_FLAGS = 0x70;   // TXB0CTRL: Abbruch, verlorene Arbitrierung, TX-Fehler.
constexpr unsigned long TX_TIMEOUT_US = 4000;  // Höchstens 4 ms auf einen freien Puffer warten.

MCP2515 canBus(CAN_CS, SPI_CLOCK_HZ, &SPI);
// Nach der Initialisierung darf der Sketch senden. Ein TX-Fehler sperrt ihn bis zum Neustart.
bool canReady = false;
// Gespeichert wird nur die letzte passende Rückmeldung des AK45-10.
bool haveFeedback = false;
unsigned long lastFeedback = 0;  // Empfangszeit in Millisekunden seit dem Start.
int16_t positionTenths = 0;       // Vorzeichenbehafteter Istwinkel in Zehntelgrad.
uint8_t motorError = 0;           // Fehlercode des Motortreibers aus dem Statusframe.

// Während CS auf LOW liegt, empfängt der MCP2515 Befehl und Adresse.
// Das zusätzliche Nullbyte liefert die SPI-Taktflanken zum Auslesen der Antwort.
uint8_t readRegister(uint8_t address) {
  SPI.beginTransaction(SPISettings(SPI_CLOCK_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(CAN_CS, LOW);
  SPI.transfer(READ_REGISTER);
  SPI.transfer(address);
  const uint8_t value = SPI.transfer(0);
  digitalWrite(CAN_CS, HIGH);
  SPI.endTransaction();
  return value;
}

// BIT MODIFY erwartet zuerst eine Maske und danach den neuen Wert.
// Dieselbe Bitmaske in beiden Bytes setzt das gewählte Bit und erhält die übrigen.
void setCanControlBit(uint8_t bit) {
  SPI.beginTransaction(SPISettings(SPI_CLOCK_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(CAN_CS, LOW);
  SPI.transfer(MODIFY_REGISTER);
  SPI.transfer(CAN_CTRL);
  SPI.transfer(bit);
  SPI.transfer(bit);
  digitalWrite(CAN_CS, HIGH);
  SPI.endTransaction();
}

// 32 Rücklesungen prüfen die SPI-Verbindung und die programmierten CAN-Zeitregister.
// Bei 8 MHz SPI traten im Aufbau sporadische Lesefehler auf. Hier wird mit 1 MHz geprüft.
bool verifyCanTiming() {
  for (uint8_t i = 0; i < 32; ++i) {
    SPI.beginTransaction(SPISettings(SPI_CLOCK_HZ, MSBFIRST, SPI_MODE0));
    digitalWrite(CAN_CS, LOW);
    SPI.transfer(READ_REGISTER);
    SPI.transfer(FIRST_TIMING_REGISTER);
    // Nach jedem gelesenen Byte erhöht der MCP2515 die Registeradresse automatisch.
    const uint8_t cnf3 = SPI.transfer(0);
    const uint8_t cnf2 = SPI.transfer(0);
    const uint8_t cnf1 = SPI.transfer(0);
    digitalWrite(CAN_CS, HIGH);
    SPI.endTransaction();
    if (cnf3 != MCP_16MHz_1000kBPS_CFG3 || cnf2 != MCP_16MHz_1000kBPS_CFG2 ||
        cnf1 != MCP_16MHz_1000kBPS_CFG1) return false;
  }
  return true;
}

// Der Reset leert alte CAN-Puffer. Danach folgen Bitrate und Normalbetrieb.
bool startCan() {
  if (canBus.reset() != MCP2515::ERROR_OK ||
      canBus.setBitrate(CAN_1000KBPS, MCP_16MHZ) != MCP2515::ERROR_OK ||
      canBus.setNormalMode() != MCP2515::ERROR_OK) return false;

  // One-Shot verhindert automatische Wiederholungen eines fehlgeschlagenen Sollwerts.
  // Die Funktion von autowp 1.3.1 prüft OSM in CANSTAT. Deshalb setzen und prüfen wir CANCTRL direkt.
  setCanControlBit(ONE_SHOT);
  return (readRegister(CAN_CTRL) & ONE_SHOT) != 0 && verifyCanTiming();
}

// Polling im Hauptprogramm ersetzt die Interrupt-Leitung INT.
// Die vollständige Frame-ID samt Formatflag und die Länge filtern andere Nachrichten aus.
void readServoFeedback() {
  can_frame frame{};
  if (canBus.readMessage(&frame) != MCP2515::ERROR_OK ||
      frame.can_id != FEEDBACK_ID || frame.can_dlc != 8) return;

  // Byte 0 ist das obere Winkelbyte, Byte 1 das untere. int16_t erhält negative Winkel.
  // Byte 7 enthält den Motorfehlercode. Die übrigen Statusbytes bleiben unbenutzt.
  positionTenths = static_cast<int16_t>((uint16_t(frame.data[0]) << 8) | frame.data[1]);
  motorError = frame.data[7];
  lastFeedback = millis();
  haveFeedback = true;
}

// Die Differenz aus zwei unsigned-Zeitstempeln funktioniert auch beim millis()-Überlauf.
bool feedbackIsFresh() {
  return haveFeedback && millis() - lastFeedback < FEEDBACK_TIMEOUT_MS;
}

// 'p' zeigt nur vorhandene Telemetrie am PC an und löst keine Bewegung aus.
void printPosition() {
  if (!canReady) {
    Serial.println(F("CAN nicht bereit. Verkabelung pruefen und Leonardo neu starten."));
    return;
  }
  if (!feedbackIsFresh()) {
    Serial.println(F("Keine aktuelle Servo-Rueckmeldung auf 0x2945."));
    return;
  }
  Serial.print(F("Istwinkel: "));
  Serial.print(positionTenths * 0.1f, 1);
  Serial.print(F(" Grad, Motorfehler="));
  Serial.println(motorError);
}

// Die Bibliothek startet die Übertragung in TXB0. Anschließend wird das Statusregister
// geprüft, bis der Controller den Frame erfolgreich abgeschlossen hat oder ein Fehler vorliegt.
// Der erfolgreiche CAN-Abschluss bestätigt die Busübertragung. Den Istwinkel liefert 'p'.
bool sendPosition(const can_frame &frame) {
  if (canBus.sendMessage(MCP2515::TXB0, &frame) != MCP2515::ERROR_OK) return false;
  const unsigned long started = micros();
  do {
    const uint8_t status = readRegister(TXB0_CTRL);
    if ((status & TX_PENDING) == 0) return (status & TX_FAILURE_FLAGS) == 0;
  } while (micros() - started < TX_TIMEOUT_US);
  return false;
}

// Jeder Tastendruck berechnet das Ziel vom zuletzt gemeldeten Istwinkel aus.
// Frische Rückmeldung und Fehlercode 0 sind Voraussetzungen für einen Bewegungssollwert.
void stepPosition(int32_t deltaTenths) {
  if (!canReady || !feedbackIsFresh() || motorError != 0) {
    printPosition();
    return;
  }

  const int32_t targetTenths = int32_t(positionTenths) + deltaTenths;
  // Die Zielposition bleibt innerhalb des Winkelbereichs, den das Statusformat abbildet.
  if (targetTenths <= -32000 || targetTenths >= 32000) {
    Serial.println(F("Ziel ausserhalb des Servo-Feedbackbereichs."));
    return;
  }

  // Der Servo-Befehl enthält einen vorzeichenbehafteten Winkel von 32 Bit und zwei 16-Bit-Werte.
  // Zehntelgrad * 1000 entspricht Grad * 10000. uint32_t erhält dabei das Bitmuster
  // negativer Sollwinkel. Drehzahl und Beschleunigung werden in Einheiten von 10 übertragen.
  const uint32_t position = static_cast<uint32_t>(targetTenths * 1000L);
  const uint16_t speed = SPEED_ERPM / 10;
  const uint16_t accel = ACCEL_ERPM_PER_SECOND / 10;
  // Big Endian. Zuerst 4 Bytes Position, dann je 2 Bytes für Drehzahl und Beschleunigung.
  const can_frame frame{POSITION_COMMAND_ID, 8, {
    uint8_t(position >> 24), uint8_t(position >> 16), uint8_t(position >> 8), uint8_t(position),
    uint8_t(speed >> 8), uint8_t(speed), uint8_t(accel >> 8), uint8_t(accel),
  }};

  if (!sendPosition(frame)) {
    // Wartende Frames werden abgebrochen. Ein bereits angenommener Sollwert bleibt beim Treiber aktiv.
    setCanControlBit(ABORT_TX);
    canReady = false;
    Serial.print(F("CAN-Sendefehler, TEC="));
    Serial.print(canBus.errorCountTX());
    Serial.print(F(", EFLG=0x"));
    Serial.println(canBus.getErrorFlags(), HEX);
    Serial.println(F("Senden gesperrt. Vor dem naechsten Versuch Leonardo neu starten."));
    return;
  }

  Serial.print(F("Sollwinkel: "));
  Serial.print(targetTenths * 0.1f, 1);
  Serial.println(F(" Grad (CAN bestaetigt)"));
}

void printMenu() {
  Serial.println(canReady ? F("AK45-10 | Servo | CAN-ID 0x45 | MCP2515 bereit") : F("MCP2515 nicht bereit"));
  Serial.print(F("p Istwinkel | + vor / - zurueck ("));
  Serial.print(STEP_TENTHS_DEG * 0.1f, 1);
  Serial.println(F(" Grad) | ? Hilfe"));
}

void setup() {
  // Beim Einschalten werden die Schnittstellen initialisiert und die Hilfe angezeigt.
  Serial.begin(115200);
  SPI.begin();
  canReady = startCan();
  printMenu();
}

void loop() {
  // Zuerst den CAN-Empfang bearbeiten, dann bei Bedarf ein Zeichen vom PC lesen.
  // Zusätzliche Zeichen des seriellen Monitors wie CR und LF bleiben unbeachtet.
  if (canReady) readServoFeedback();
  if (!Serial.available()) return;

  switch (Serial.read()) {
    case 'p': printPosition(); break;
    case '+': stepPosition(STEP_TENTHS_DEG); break;
    case '-': stepPosition(-STEP_TENTHS_DEG); break;
    case '?': printMenu(); break;
  }
}
