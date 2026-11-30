// * the wiring is drawn in images/simple-wiring.svg, the README shows it too

#include <SoftwareSerial.h>
#include <FlipperLog.h>

const int BUTTON_PIN = 2;
const int LED_PIN = 8;
const unsigned long DEBOUNCE_MS = 50;
const unsigned long BAUD_RATE = 9600;

const int INFO_EVERY = 2;
const int ERROR_EVERY = 3;
const int WARN_EVERY = 4;
const int LED_EVERY = 5;
const int PLAIN_EVERY = 6;

// ? pin 11 is TX and goes to the Flipper's RX pin, pin 10 is RX and stays unconnected
SoftwareSerial flipper(10, 11);

int clicks = 0;
int lastReading = HIGH;
int stableState = HIGH;
unsigned long lastChange = 0;

void logRandomError() {
  switch (random(3)) {
    case 0:
      FlipperLog.error(F("Sensor not responding"));
      break;
    case 1:
      FlipperLog.error(F("Checksum mismatch on click "), clicks);
      break;
    default:
      FlipperLog.error(F("Dropped "), random(1, 9), F(" bytes"));
      break;
  }
}

void onClick() {
  clicks++;

  // ? the time of the first press differs on every run, which makes it a good seed
  if (clicks == 1) {
    randomSeed(micros());
  }

  FlipperLog.debug(F("Button pressed"));
  FlipperLog.value(F("clicks"), clicks);
  FlipperLog.value(F("uptime"), millis() / 1000.0, F("s"));

  // ? print() and println() work as they do on Serial, the finished line arrives as INFO
  FlipperLog.print(F("Settled after "));
  FlipperLog.print(millis() - lastChange);
  FlipperLog.println(F(" ms"));

  if (clicks % INFO_EVERY == 0) {
    FlipperLog.info(F("Click "), clicks, F(" is even"));
  }

  if (clicks % ERROR_EVERY == 0) {
    logRandomError();
  }

  if (clicks % WARN_EVERY == 0) {
    FlipperLog.warn(F("Click "), clicks, F(" is a multiple of "), WARN_EVERY);
  }

  // ? written straight to the port without the library, the Flipper shows it as a plain line
  if (clicks % PLAIN_EVERY == 0) {
    flipper.println(F("A plain line from the sketch"));
  }

  bool on = clicks % LED_EVERY == 0;
  digitalWrite(LED_PIN, on ? HIGH : LOW);

  if (on) {
    FlipperLog.info(F("LED on"));
  }
}

void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);

  flipper.begin(BAUD_RATE);

  FlipperLog.begin(flipper, F("simple"));
  FlipperLog.info(F("Boot ok"));
}

void loop() {
  FlipperLog.update();

  int reading = digitalRead(BUTTON_PIN);

  if (reading != lastReading) {
    lastChange = millis();
    lastReading = reading;
  }

  if (millis() - lastChange > DEBOUNCE_MS && reading != stableState) {
    stableState = reading;

    if (stableState == LOW) {
      onClick();
    }
  }
}
