#include <SoftwareSerial.h>
#include "VoiceRecognitionV3.h"

// Voice Recognition Module Pins (TXD -> 2, RXD -> 3)
VR myVR(2, 3);
uint8_t buf[64];
bool isStopped = false; // Tracks whether the car is halted by voice command

// Motor Driver Pins (L298N)
#define ENA 5   // PWM pin (left motor speed)
#define IN1 7   // left motor direction
#define IN2 8
#define IN3 9   // right motor direction
#define IN4 10
#define ENB 6   // PWM pin (right motor speed)

#define TRIG_PIN 11  // Ultrasonic sensor Trigger
#define ECHO_PIN 12  // Ultrasonic sensor Echo

// HW-871 Line Sensor Pins (left to right)
#define SENSOR1 A0  // Outer Left
#define SENSOR2 A1  // Inner Left
#define SENSOR3 A2  // Center
#define SENSOR4 A3  // Inner Right
#define SENSOR5 A4  // Outer Right

// Signal Output Pins to Arduino 2 (replacing Elechouse OUT4, OUT5, OUT6)
#define SIG_OUT4 4   // Connect to Arduino 2 Pin 12 (Plays 0003 then 0004)
#define SIG_OUT5 13  // Connect to Arduino 2 Pin 13 (Plays 0001)
#define SIG_OUT6 A5  // Connect to Arduino 2 Pin 8  (Plays 0002)

// NOTE: Set this to LOW if Arduino 2 uses INPUT_PULLUP (active-LOW),
// or HIGH if Arduino 2 triggers when the pin goes HIGH.
#define TRIGGER_STATE HIGH
#define IDLE_STATE    LOW

// Speeds (0 - 255 PWM range)
int baseSpeed = 160;  // Cruise speed for straight paths
int maxSpeed  = 220;  // Speed for sharper turns

int lastDir = 0;  // -1 = line last seen on the left, +1 = on the right, 0 = unknown

enum RobotState {
  LINE_FOLLOWING,
  DETOUR_OUT,
  BYPASS_OBSTACLE,
  FIND_LINE
};

RobotState currentState = LINE_FOLLOWING;

void setup() {
  // Initialize Signal Output Pins to Arduino 2
  pinMode(SIG_OUT4, OUTPUT);
  pinMode(SIG_OUT5, OUTPUT);
  pinMode(SIG_OUT6, OUTPUT);
  digitalWrite(SIG_OUT4, IDLE_STATE);
  digitalWrite(SIG_OUT5, IDLE_STATE);
  digitalWrite(SIG_OUT6, IDLE_STATE);

  // Initialize Voice Recognition Module
  myVR.begin(9600);
  
  myVR.load((uint8_t)0); // "Halt" (centered speed 160/160)
  myVR.load((uint8_t)1); // "Start"
  myVR.load((uint8_t)2); // "Halt" (slight turn speed 80/160)
  myVR.load((uint8_t)4); // Voice command for Track 0003 + 0004
  myVR.load((uint8_t)5); // Voice command for Track 0001
  myVR.load((uint8_t)6); // Voice command for Track 0002

  // Motor Driver Setup
  pinMode(ENA, OUTPUT);
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  pinMode(ENB, OUTPUT);

  // HW-871 Sensor Setup
  pinMode(SENSOR1, INPUT);
  pinMode(SENSOR2, INPUT);
  pinMode(SENSOR3, INPUT);
  pinMode(SENSOR4, INPUT);
  pinMode(SENSOR5, INPUT);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  Stop();
  delay(1000);  // Time to place the car on the line
}

// Sends a clean 300ms pulse to Arduino 2
void sendSignal(int pin) {
  digitalWrite(pin, TRIGGER_STATE);
  delay(300);
  digitalWrite(pin, IDLE_STATE);
}

void checkVoice() {
  int ret = myVR.recognize(buf, 15);
  if (ret > 0) {
    switch (buf[1]) {
      case 0:
        isStopped = true;
        Stop();
        break;
      case 1:
        isStopped = false;
        break;
      case 4:
        sendSignal(SIG_OUT4);
        break;
      case 5:
        sendSignal(SIG_OUT5);
        break;
      case 6:
        sendSignal(SIG_OUT6);
        break;
      default:
        break;
    }
  }
}

void loop() {
  // 1. Always check for voice commands first
  checkVoice();

  // 2. If stopped by voice, hold position and skip all movement logic
  if (isStopped) {
    Stop();
    return;
  }

  // 3. Normal Line Following & Obstacle Avoidance State Machine
  switch (currentState) {
    case LINE_FOLLOWING:
      if (getDistance() < 10) { // Obstacle closer than 10 cm
        Stop();
        delay(200);
        currentState = DETOUR_OUT;
      } else {
        followLine();
      }
      break;

    case DETOUR_OUT:
      // Turn right 90 degrees away from obstacle
      setMotors(maxSpeed / 2, maxSpeed, true, true); 
      delay(600); 
      currentState = BYPASS_OBSTACLE;
      break;

    case BYPASS_OBSTACLE:
      // Drive forward past the side of the obstacle
      setMotors(baseSpeed, baseSpeed, true, false);
      delay(600); 
      currentState = FIND_LINE;
      break;

    case FIND_LINE:
      // Curve back toward track to locate line
      setMotors(maxSpeed, maxSpeed / 2, false, false); 
      delay(600);
      // Check if any IR sensor detects dark track
      if (digitalRead(SENSOR1) == LOW || digitalRead(SENSOR2) == LOW || 
          digitalRead(SENSOR3) == LOW || digitalRead(SENSOR4) == LOW || 
          digitalRead(SENSOR5) == LOW) {
        currentState = LINE_FOLLOWING; // Line re-acquired!
      }
      break;
  }
}

int getDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 20000);
  if (duration == 0) {
    return 400; 
  }
  return duration * 0.034 / 2;
}

// ----------------------------------------------------
// 5-Channel Line Following Logic
// ----------------------------------------------------
void followLine() {
  bool s1 = digitalRead(SENSOR1) == LOW;
  bool s2 = digitalRead(SENSOR2) == LOW;
  bool s3 = digitalRead(SENSOR3) == LOW;
  bool s4 = digitalRead(SENSOR4) == LOW;
  bool s5 = digitalRead(SENSOR5) == LOW;

  // 1. All sensors on dark -> finish mark, stop
  if (s1 && s2 && s3 && s4 && s5) {
    Stop();
  }
  // 2. Line centered -> drive straight
  else if (s3) {
    setMotors(baseSpeed, baseSpeed, true, false);
  }
  // 3. Line slightly left (S2) -> gentle left
  else if (s2) {
    setMotors(baseSpeed / 2, baseSpeed, true, false);
    lastDir = -1;
  }
  // 4. Line slightly right (S4) -> gentle right
  else if (s4) {
    setMotors(baseSpeed, baseSpeed / 2, true, false);
    lastDir = 1;
  }
  // 5. Line far left (S1) -> sharp left
  else if (s1) {
    setMotors(maxSpeed / 2, maxSpeed, true, true);
    lastDir = -1;
  }
  // 6. Line far right (S5) -> sharp right
  else if (s5) {
    setMotors(maxSpeed, maxSpeed / 2, false, false);
    lastDir = 1;
  }
  // 7. Line lost -> turn toward lastDir for a set duration, then stop completely
  else {
    unsigned long searchStartTime = millis();
    const unsigned long searchTimeout = 1000;

    while (millis() - searchStartTime < searchTimeout) {
      checkVoice();
      if (isStopped) {
        Stop();
        return;
      }

      if (lastDir < 0) {
        setMotors(maxSpeed / 2, maxSpeed, true, true);
      } 
      else if (lastDir > 0) {
        setMotors(maxSpeed, maxSpeed / 2, false, false);
      } 
      else {
        break;
      }

      if (digitalRead(SENSOR1) == LOW || 
          digitalRead(SENSOR2) == LOW || 
          digitalRead(SENSOR3) == LOW || 
          digitalRead(SENSOR4) == LOW || 
          digitalRead(SENSOR5) == LOW) {
        return;
      }
    }
    Stop();
  }
}

// ----------------------------------------------------
// Motor Control Helpers
// ----------------------------------------------------
void setMotors(int leftSpeed, int rightSpeed, bool leftFwd, bool rightFwd) {
  analogWrite(ENA, leftSpeed);
  analogWrite(ENB, rightSpeed);

  digitalWrite(IN1, leftFwd ? HIGH : LOW);
  digitalWrite(IN2, leftFwd ? LOW : HIGH);

  digitalWrite(IN3, rightFwd ? HIGH : LOW);
  digitalWrite(IN4, rightFwd ? LOW : HIGH);
}

void Stop() {
  analogWrite(ENA, 0);
  analogWrite(ENB, 0);
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);
}