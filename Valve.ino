#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>

// ==========================================
// PIN CONNECTIONS & WIRELESS CONFIGURATION
// ==========================================
// nRF24L01 SPI Wiring:
// CE   -> Pin 9
// CSN  -> Pin 10
// SCK  -> Pin 13
// MOSI -> Pin 11
// MISO -> Pin 12
// VCC  -> 3.3V (Never connect to 5V)
// GND  -> GND
RF24 radio(9, 10);

// Relay Module Wiring (SRD-05VDC-SL-C, Active-LOW):
// IN  -> Pin 7
// VCC -> 5V
// GND -> GND
const int relayPin = 7;

// Shared 5-byte pipe address (must match Board 2 transmitter)
const byte address[6] = "00001";

// Latch flag: once true, valve remains locked closed until hardware Reset
bool valveLockedClosed = false;

void setup() {
  Serial.begin(9600);

  // Configure relay pin and keep valve OPEN by default (HIGH = relay coil OFF)
  pinMode(relayPin, OUTPUT);
  digitalWrite(relayPin, HIGH);

  // Initialize nRF24L01 wireless module
  if (!radio.begin()) {
    Serial.println(F("[ERROR] nRF24L01 module not detected! Check wiring."));
    while (1); // Halt if radio hardware fails
  }

  // Enable Auto-Acknowledgment and configure receiver address
  radio.setAutoAck(true);
  radio.openReadingPipe(0, address);
  radio.setPALevel(RF24_PA_LOW);

  // Switch radio to Receiver mode
  radio.startListening();

  Serial.println(F("[INIT] Board 1 (Valve Controller) Ready. Valve OPEN."));
}

void loop() {
  // Listen for incoming commands only if the valve is not already latched closed
  if (!valveLockedClosed && radio.available()) {
    char receivedCommand[32] = "";
    radio.read(&receivedCommand, sizeof(receivedCommand));

    Serial.print(F("[WIRELESS] Command Received: "));
    Serial.println(receivedCommand);

    // Trigger permanent shutdown on receiving "SHUTOFF"
    if (String(receivedCommand) == "SHUTOFF") {
      digitalWrite(relayPin, LOW); // Energize Active-LOW relay -> Close Valve
      valveLockedClosed = true;    // Latch closed state
      radio.stopListening();       // Stop listening to prevent re-triggering

      Serial.println(F("[ACTION] Valve LOCKED CLOSED. Press Reset button to reopen."));
    }
  }
}
