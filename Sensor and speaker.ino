#include <SoftwareSerial.h>
#include "DFRobotDFPlayerMini.h"
#include <Servo.h>

// ==========================================
// PIN CONNECTIONS & WIRING GUIDE
// ==========================================

// 1. SPEAKER MODULE (DFPlayer Mini)
// Pin 10 connects to DFPlayer TX
// Pin 11 connects to DFPlayer RX (Use a 1k resistor on this wire)
// Pin 4  connects to DFPlayer BUSY pin
SoftwareSerial mySoftwareSerial(10, 11); 
DFRobotDFPlayerMini myDFPlayer;
const int busyPin = 4;

// 2. SERVO MOTOR
int servoPin = 9;            // Pin 9 connects to Servo (Orange/Yellow wire)
Servo myServo;
unsigned long lastServoMove = 0; 
int servoStep = 0;               

// 3. GAS & FIRE SENSORS (Digital Pins)
const int flameLeftPin = 5;  // Pin 5 connects to Left Flame Sensor (D0 pin)
const int mq6Pin = 6;        // Pin 6 connects to MQ-6 Gas Sensor (D0 pin)
const int flameRightPin = 7; // Pin 7 connects to Right Flame Sensor (D0 pin)

// 4. ELECHOUSE VOICE RECOGNITION MODULE
const int elechouseOut4Pin = 12; // Pin 12 -> OUT4 (Plays 0003 then 0004 once)
const int elechouseOut5Pin = 13; // Pin 13 -> OUT5 (Plays 0001)
const int elechouseOut6Pin = 8;  // Pin 8  -> OUT6 (Plays 0002)

// Track states so signals trigger once per activation instead of spamming
bool fireAlarmActive = false;
bool gasAlarmActive = false;
bool out4Active = false;
bool out5Active = false;
bool out6Active = false;

// Queue variable to automatically play 0004 right after 0003 finishes
bool playTrack4Next = false;

// Helper function to map track numbers to human-readable descriptions
const char* getTrackDescription(int trackNumber) {
  switch (trackNumber) {
    case 1: return "0001 - Fire detected";
    case 2: return "0002 - Gas detected";
    case 3: return "0003 - Gas sensor reading normal";
    case 4: return "0004 - Fire sensor reading normal";
    default: return "Unknown track";
  }
}

// Helper function to start a track from the "mp3" folder and wait for BUSY to go LOW
void playAudioTrack(int trackNumber) {
  Serial.print(F("[AUDIO] Requesting track: "));
  Serial.println(getTrackDescription(trackNumber));

  myDFPlayer.playMp3Folder(trackNumber);

  // Wait up to 1.5 seconds for BUSY pin to drop LOW (confirming audio started)
  unsigned long startTime = millis();
  while (digitalRead(busyPin) == HIGH && millis() - startTime < 1500) {
    delay(10);
  }

  if (digitalRead(busyPin) == LOW) {
    Serial.print(F("[AUDIO] Playback confirmed (BUSY LOW) in "));
    Serial.print(millis() - startTime);
    Serial.println(F(" ms."));
  } else {
    Serial.println(F("[AUDIO WARNING] Timed out waiting for BUSY pin to go LOW! Check SD card/wiring."));
  }
}

void setup() {
  Serial.begin(9600);
  while (!Serial) { ; } // Wait for serial port to connect (useful for native USB boards)
  
  Serial.println(F("=========================================="));
  Serial.println(F("SYSTEM BOOTING..."));
  Serial.println(F("=========================================="));

  mySoftwareSerial.begin(9600);
  
  // DFPlayer BUSY pin
  pinMode(busyPin, INPUT);

  // Sensor pins
  pinMode(flameLeftPin, INPUT);
  pinMode(mq6Pin, INPUT);
  pinMode(flameRightPin, INPUT);

  // Elechouse pins
  pinMode(elechouseOut4Pin, INPUT);
  pinMode(elechouseOut5Pin, INPUT);
  pinMode(elechouseOut6Pin, INPUT);

  // Attach the servo to Pin 9
  myServo.attach(servoPin);
  Serial.println(F("[INIT] Servo attached to Pin 9."));
  
  Serial.println(F("[INIT] Initializing DFPlayer Mini..."));
  if (myDFPlayer.begin(mySoftwareSerial)) {
    Serial.println(F("[INIT] DFPlayer Mini online!"));
    delay(500);
    myDFPlayer.volume(30); // Set volume to maximum
    delay(200);
    myDFPlayer.volume(30); // Send twice so module applies it reliably
    delay(200);
    Serial.println(F("[INIT] DFPlayer volume set to 30."));
  } else {
    Serial.println(F("[ERROR] DFPlayer Mini failed to initialize! Check wiring, power, and SD card."));
  }

  Serial.println(F("[INIT] Setup complete. Entering main loop..."));
  Serial.println(F("------------------------------------------"));
}

void loop() {
  // ==========================================
  // 1. CHECK IF TRACK 0004 IS QUEUED AFTER 0003
  // ==========================================
  if (playTrack4Next && digitalRead(busyPin) == HIGH) {
    Serial.println(F("[QUEUE] Track 0003 finished. Triggering queued Track 0004..."));
    playTrack4Next = false;
    playAudioTrack(4); // Play 0004 ("Fire sensor reading normal")
  }

  // ==========================================
  // 2. READ SENSORS (Active LOW)
  // ==========================================
  bool leftFlame = (digitalRead(flameLeftPin) == LOW);
  bool rightFlame = (digitalRead(flameRightPin) == LOW);
  bool fireDanger = (leftFlame || rightFlame);
  bool gasDanger = (digitalRead(mq6Pin) == LOW);

  // Fire detected by either IR sensor -> Play 0001
  if (fireDanger) {
    if (!fireAlarmActive) {
      Serial.print(F("[SENSOR ALERT] Fire detected! Triggered by: "));
      if (leftFlame && rightFlame) Serial.println(F("BOTH Left & Right Flame Sensors"));
      else if (leftFlame) Serial.println(F("Left Flame Sensor (Pin 5)"));
      else Serial.println(F("Right Flame Sensor (Pin 7)"));

      playTrack4Next = false;
      playAudioTrack(1);
      Serial.println('#'); // Preserved original '#' signal with newline for cleaner serial output
      fireAlarmActive = true;
    }
  } else {
    if (fireAlarmActive) {
      Serial.println(F("[SENSOR CLEAR] Fire sensors returned to normal."));
      fireAlarmActive = false;
    }
  }

  // Gas detected by MQ-6 -> Play 0002
  if (gasDanger) {
    if (!gasAlarmActive) {
      Serial.println(F("[SENSOR ALERT] Gas detected by MQ-6 Sensor (Pin 6)!"));
      playTrack4Next = false;
      playAudioTrack(2);
      Serial.println('#'); // Preserved original '#' signal
      gasAlarmActive = true;
    }
  } else {
    if (gasAlarmActive) {
      Serial.println(F("[SENSOR CLEAR] MQ-6 gas sensor returned to normal."));
      gasAlarmActive = false;
    }
  }

  // ==========================================
  // 3. READ ELECHOUSE VOICE BOARD (Active HIGH)
  // ==========================================
  bool out4Signal = (digitalRead(elechouseOut4Pin) == HIGH);
  bool out5Signal = (digitalRead(elechouseOut5Pin) == HIGH);
  bool out6Signal = (digitalRead(elechouseOut6Pin) == HIGH);

  // Pin 12 (OUT4) -> Play 0003 and 0004 once
  if (out4Signal) {
    if (!out4Active) {
      Serial.println(F("[VOICE CMD] Elechouse OUT4 (Pin 12) triggered -> Playing status normal sequence."));
      playAudioTrack(3);     // Start 0003
      playTrack4Next = true; // Queue 0004 to start automatically when 0003 ends
      Serial.println(F("[QUEUE] Track 0004 queued to play after 0003 finishes."));
      out4Active = true;
    }
  } else {
    if (out4Active) {
      Serial.println(F("[VOICE CMD] Elechouse OUT4 (Pin 12) signal ended."));
      out4Active = false;
    }
  }

  // Pin 13 (OUT5) -> Play 0001
  if (out5Signal) {
    if (!out5Active) {
      Serial.println(F("[VOICE CMD] Elechouse OUT5 (Pin 13) triggered -> Simulating Fire Alert."));
      playTrack4Next = false;
      playAudioTrack(1);
      Serial.println('#');
      out5Active = true;
    }
  } else {
    if (out5Active) {
      Serial.println(F("[VOICE CMD] Elechouse OUT5 (Pin 13) signal ended."));
      out5Active = false;
    }
  }

  // Pin 8 (OUT6) -> Play 0002
  if (out6Signal) {
    if (!out6Active) {
      Serial.println(F("[VOICE CMD] Elechouse OUT6 (Pin 8) triggered -> Simulating Gas Alert."));
      playTrack4Next = false;
      playAudioTrack(2);
      Serial.println('#');
      out6Active = true;
    }
  } else {
    if (out6Active) {
      Serial.println(F("[VOICE CMD] Elechouse OUT6 (Pin 8) signal ended."));
      out6Active = false;
    }
  }

  // ==========================================
  // 4. YOUR SERVO SEQUENCE (Non-Blocking)
  // ==========================================
  // This triggers exactly once every 1000 milliseconds (1 second)
  if (millis() - lastServoMove >= 1000) {
    lastServoMove = millis(); // Reset the timer
    
    if (servoStep == 0) {
      myServo.write(0);
      // Uncomment the line below if you want servo debug prints (hidden by default so it doesn't flood the monitor)
      // Serial.println(F("[SERVO] Moved to 0 degrees"));
      servoStep = 1;      // Next time, go to step 1
    } 
    else if (servoStep == 1) {
      myServo.write(90);
      // Serial.println(F("[SERVO] Moved to 90 degrees"));
      servoStep = 2;      // Next time, go to step 2
    } 
    else if (servoStep == 2) {
      myServo.write(180);
      // Serial.println(F("[SERVO] Moved to 180 degrees"));
      servoStep = 0;      // Reset back to start
    }
  }
  
  delay(20); 
}