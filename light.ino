#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>
#include <Adafruit_NeoPixel.h>

// ==========================================
// PIN DEFINITIONS & CONFIGURATION
// ==========================================
// nRF24L01 SPI Wiring:
// CE -> 9, CSN -> 10, SCK -> 13, MOSI -> 11, MISO -> 12, VCC -> 3.3V
RF24 radio(9, 10);
const byte address[6] = "00001";

// NeoPixel Ring Wiring:
// Data In -> Pin 6
#define LED_PIN    6
#define LED_COUNT  24  // 12 LEDs on Ring 1 + 12 LEDs on Ring 2
Adafruit_NeoPixel ring(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

// Blinking & Timeout Variables
bool isShutoffAlert = false;
bool ledState = false;
unsigned long alertStartTime = 0;
unsigned long previousBlinkMillis = 0;

const unsigned long blinkInterval = 300;    // Blink speed (300ms)
const unsigned long alertDuration = 12000;  // Auto-reset after 12 seconds (12000ms)

// Helper function to set all 24 LEDs to a single color
void setRingColor(uint8_t r, uint8_t g, uint8_t b) {
  for (int i = 0; i < LED_COUNT; i++) {
    ring.setPixelColor(i, ring.Color(r, g, b));
  }
  ring.show();
}

void setup() {
  Serial.begin(9600);

  // Initialize NeoPixel Rings to solid Green
  ring.begin();
  ring.setBrightness(60);
  setRingColor(0, 255, 0);

  // Initialize nRF24L01 wireless module
  if (!radio.begin()) {
    Serial.println("ERROR: nRF24L01 wireless module not detected. Check wiring!");
    while (1); 
  }

  radio.setAutoAck(true);
  radio.openWritingPipe(address);
  radio.setPALevel(RF24_PA_LOW);
  radio.stopListening();

  Serial.println("Board 2 Ready: Solid Green = Normal | '#' = SHUTOFF (Blink Red for 12s)");
}

void loop() {
  // 1. Check for incoming Serial commands
  if (Serial.available()) {
    char cmd = Serial.read();

    if (cmd == '#') {
      const char text[] = "SHUTOFF";
      
      if (radio.write(&text, sizeof(text))) {
        Serial.println("Sent: SHUTOFF (ACK received from Valve Unit)");
      } else {
        Serial.println("Failed: No ACK from Valve Unit (Check receiver power/range)");
      }

      // Start or restart the 12-second red blinking alert
      isShutoffAlert = true;
      ledState = true;
      alertStartTime = millis();
      previousBlinkMillis = millis();
      setRingColor(255, 0, 0); // Immediately turn Red
    } 
    else if (cmd == '*') {
      const char text[] = "OPEN";
      
      if (radio.write(&text, sizeof(text))) {
        Serial.println("Sent: OPEN (ACK received from Valve Unit)");
      } else {
        Serial.println("Failed: No ACK from Valve Unit (Check receiver power/range)");
      }

      // Immediately return to solid Green if '*' ever arrives
      isShutoffAlert = false;
      setRingColor(0, 255, 0);
    }
  }

  // 2. Handle Red Blinking & 12-Second Auto-Reset
  if (isShutoffAlert) {
    unsigned long currentMillis = millis();

    // Check if 12 seconds have elapsed since the '#' trigger
    if (currentMillis - alertStartTime >= alertDuration) {
      isShutoffAlert = false;
      setRingColor(0, 255, 0); // Return to normal solid Green
      Serial.println("Alert timeout: Rings returned to Green.");
    } 
    // Otherwise, keep blinking Red
    else if (currentMillis - previousBlinkMillis >= blinkInterval) {
      previousBlinkMillis = currentMillis;
      ledState = !ledState;

      if (ledState) {
        setRingColor(255, 0, 0); // Red ON
      } else {
        setRingColor(0, 0, 0);   // OFF
      }
    }
  }
}