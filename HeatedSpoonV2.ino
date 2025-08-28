#include "LedControl.h"

// === Display ===
LedControl lc = LedControl(12, 11, 10, 1); // DIN, CLK, CS, 1 display

// === Pin Definitions ===
const int buttonA = 3;  // Increase
const int buttonB = 4;  // Decrease
const int buttonC = 5;  // Always ON toggle
const int ledPin  = 6;  // Red LED
const int thermistorPin = A0; // Analog input for thermistor
const int relayPin = 7;

// === Debounce Settings ===
const unsigned long debounceDelay = 50;

// === Button States ===
bool btnAState = false;
bool btnBState = false;
bool btnCState = false;
bool lastBtnCState = false;
bool alwaysOn = false;

unsigned long lastDebounceTimeA = 0;
unsigned long lastDebounceTimeB = 0;
unsigned long lastDebounceTimeC = 0;

int lastRawA = HIGH;
int lastRawB = HIGH;
int lastRawC = HIGH;

// === Adjustable Value (available globally) ===
int adjustableValue = 25; // Initial, range 0–150

// === Adjustment Timing ===
unsigned long lastAdjustTime = 0;
const unsigned long adjustInterval = 200; // ms

// === Thermistor Calculation Constants ===
const float R_FIXED = 10000.0;      // 10K fixed resistor
const float BETA = 3950.0;          // Beta coefficient
const float T0 = 298.15;            // 25°C in Kelvin
const float R0 = 10000.0;           // Resistance at 25°C

//new test filter bs
float smoothedTemperatureC = 25.0;  // Initial temp for smoothing
const float alpha = 0.1;            // Smoothing factor (0.0 - 1.0)
//keepons
unsigned long redLEDTurnOffTime = 0;
bool redLEDDelayActive = false;

// === Timing for temp sampling ===
unsigned long lastTempSample = 0;
const unsigned long tempSampleInterval = 1000;
float currentTemperatureC = 0.0;

void setup() {
  pinMode(buttonA, INPUT_PULLUP);
  pinMode(buttonB, INPUT_PULLUP);
  pinMode(buttonC, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);
  pinMode(relayPin, OUTPUT);
digitalWrite(relayPin, HIGH);  // Ensure relay starts OFF
  digitalWrite(ledPin, LOW);

  lc.shutdown(0, false);
  lc.setIntensity(0, 8);
  lc.clearDisplay(0);
}

void loop() {
  readButtons();

  int activeButtons = (btnAState ? 1 : 0) + (btnBState ? 1 : 0) + (btnCState ? 1 : 0);

  // === Toggle alwaysOn state ===
 if (btnCState && !lastBtnCState) {
  alwaysOn = !alwaysOn;

  if (!alwaysOn) {
    lc.clearDisplay(0);
  digitalWrite(relayPin, HIGH);  // Ensure relay is OFF
    // Start red LED delay timer
    redLEDTurnOffTime = millis() + 10000;  // 10 seconds
    redLEDDelayActive = true;
  }
}
  lastBtnCState = btnCState;

  // === Standby Mode: 2 or more buttons ===
  if (activeButtons >= 2) {
    digitalWrite(ledPin, LOW);
    lc.clearDisplay(0);
    return;
  }

  if (alwaysOn) {
    digitalWrite(ledPin, HIGH);

    // === Adjust Value ===
    if (millis() - lastAdjustTime >= adjustInterval) {
      if (btnAState) {
        if (adjustableValue < 150) adjustableValue++;
      } else if (btnBState) {
        if (adjustableValue > 0) adjustableValue--;
      }
      lastAdjustTime = millis();
    }

    // === Sample Thermistor Temperature ===
   if (millis() - lastTempSample >= tempSampleInterval) {
  float rawTemp = readThermistorTemp();

  // Sanity check to prevent bogus values
  if (rawTemp > -50 && rawTemp < 150) {
    smoothedTemperatureC = alpha * rawTemp + (1.0 - alpha) * smoothedTemperatureC;
  }

  currentTemperatureC = smoothedTemperatureC;
  lastTempSample = millis();
}

    // === Display Values ===
    displayLeftTemp((int)round(currentTemperatureC));  // Show calculated temp
    displayRightValue(adjustableValue);                // Show adjustable value
        // === Relay Logic ===
    if (adjustableValue > currentTemperatureC) {
      digitalWrite(relayPin, LOW);  // Trigger relay
    } else {
      digitalWrite(relayPin, HIGH);   // Release relay
    }
    } else {
    // Check if red LED delay is active
    if (redLEDDelayActive) {
      unsigned long remaining = redLEDTurnOffTime - millis();
      
      if (remaining > 0) {
        // LED Fade
        int brightness = map(remaining, 10000, 0, 255, 0);
        brightness = constrain(brightness, 0, 255);
        analogWrite(ledPin, brightness);

        // Display "HOT" and adjustable value
        displayHotMessage();
        clearRightDisplay();

      } else {
        analogWrite(ledPin, 0);
        redLEDDelayActive = false;
        lc.clearDisplay(0);
      }
    } else {
      analogWrite(ledPin, 0);
redLEDDelayActive = false;
clearDisplaySafe();

// Prevent accidental redraw in next loop
lastBtnCState = btnCState = false;
btnAState = btnBState = false;

    }
  }
}

// === Display Functions ===

void displayLeftTemp(int tempC) {
  // Display "XXXC" — 3-digit temp and C
  lc.setDigit(0, 7, (tempC / 100) % 10, false);      // Hundreds
  lc.setDigit(0, 6, (tempC / 10) % 10, false);       // Tens
  lc.setDigit(0, 5, tempC % 10, false);              // Ones
  lc.setChar(0, 4, 'C', false);                      // 'C'
}

void displayRightValue(int val) {
  // Display 3-digit value (XXX)
  lc.setDigit(0, 3, (val / 100) % 10, false);
  lc.setDigit(0, 2, (val / 10) % 10, false);
  lc.setDigit(0, 1, val % 10, false);
  lc.setChar(0, 0, 'c', false);  // c
}

// === Thermistor Read ===
float readThermistorTemp() {
  int analogValue = analogRead(thermistorPin);

  // Convert analog reading to resistance of the thermistor
  float voltage = analogValue * (5.0 / 1023.0);

  // Avoid divide-by-zero or invalid readings
  if (voltage <= 0.0 || voltage >= 5.0) return -1000.0;

  // Using voltage divider formula:
  // Vout = Vcc * (R_therm / (R_FIXED + R_therm))
  // Solve for R_therm:
  float R_therm = (R_FIXED * voltage) / (5.0 - voltage);

  // === Beta Formula ===
  float steinhart;
  steinhart = log(R_therm / R0);              // ln(Rt / R0)
  steinhart = (1.0 / T0) + (steinhart / BETA); // 1/T = 1/T0 + ln(Rt/R0)/B
  steinhart = 1.0 / steinhart;                // Invert to get T
  return steinhart - 273.15;                  // Convert Kelvin to °C
}

// === Debounce Logic ===
void readButtons() {
  int readingA = digitalRead(buttonA);
  int readingB = digitalRead(buttonB);
  int readingC = digitalRead(buttonC);

  if (readingA != lastRawA) lastDebounceTimeA = millis();
  if ((millis() - lastDebounceTimeA) > debounceDelay) btnAState = (readingA == LOW);
  lastRawA = readingA;

  if (readingB != lastRawB) lastDebounceTimeB = millis();
  if ((millis() - lastDebounceTimeB) > debounceDelay) btnBState = (readingB == LOW);
  lastRawB = readingB;

  if (readingC != lastRawC) lastDebounceTimeC = millis();
  if ((millis() - lastDebounceTimeC) > debounceDelay) btnCState = (readingC == LOW);
  lastRawC = readingC;
}

void displayHotMessage() {
  // Define custom segment bitmaps for H, O, T, [blank]
  byte segH = B01110110;
  byte segO = B00111111;
  byte segT = B00000111;
  byte segBlank = B00000000;

  //lc.setRow(0, 7, segH);      // Leftmost digit
  lc.setChar(0,7, 'H', false);
  lc.setChar(0, 6, '0',false);
  lc.setRow(0, 5, segT);
  lc.setRow(0, 4, segBlank);  // Spacer
}

void clearRightDisplay() {
  for (int i = 3; i >= 0; i--) {
    lc.setChar(0, i, ' ', false);  // clear each digit
  }
}

void clearDisplaySafe() {
  for (int i = 0; i < 8; i++) {
    lc.setRow(0, i, 0);  // Clear each digit
   // delay(100);
  }
}
