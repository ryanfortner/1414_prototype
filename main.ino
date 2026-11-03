#include <DIYables_4Digit7Segment_TM1637.h>
#include <ESP32Servo.h>

#define DISP_CLK_PIN 21
#define DISP_DIO_PIN 22
#define SERVO_LEFT_PIN 25
#define SERVO_RIGHT_PIN 33
#define BUTTON_GREEN_PIN 26
#define BUTTON_BLUE_PIN 27

/* SHAKE SETTINGS */
const float CENTER = 79.0;
const float NORMAL_AMP = 5.0; // degrees each side of center (change as needed)
const float NORMAL_HZ  = 6.0; // swings per second
const unsigned long HOLD_MS = 150; // shake keeps going this long after the last press/hold

/* COMBO SETTINGS */
const unsigned long COMBO_WINDOW = 1000;  // all presses must happen within this time

/* Servo/Beam constructor */
struct Beam {
  Servo servo;
  bool active = false;
  unsigned long startMs = 0;
  unsigned long durationMs = 0;
  float amplitude = 0;
  float freqHz = 0;
};
Beam leftBeam, rightBeam;

void writeAngle(Beam &s, float angle) {
  s.servo.writeMicroseconds(544 + angle * (2400 - 544) / 180.0);
}

// start or extend an already running shake
void shake(Beam &s, unsigned long durationMs, float amp, float hz) {
  unsigned long now = millis();
  if (!s.active) {
    s.active = true;
    s.startMs = now;
    s.durationMs = durationMs;
  } else {
    unsigned long wantEnd = now + durationMs;
    unsigned long curEnd = s.startMs + s.durationMs;
    if (wantEnd > curEnd) s.durationMs = wantEnd - s.startMs;
  }
  if (amp > s.amplitude || !s.active) s.amplitude = amp;
  s.freqHz = hz;
}

// Call every loop pass
void updateServo(Beam &s, float offset) {
  if (!s.active) return;
  unsigned long elapsed = millis() - s.startMs;
  if (elapsed >= s.durationMs) {
    s.active = false;
    s.amplitude = 0;
    writeAngle(s, CENTER+offset);
    return;
  }
  float angle = CENTER + s.amplitude * sin(2 * PI * s.freqHz * elapsed / 1000.0);
  writeAngle(s, angle);
}

/* TIMER / GAME STATE */
DIYables_4Digit7Segment_TM1637 display(DISP_CLK_PIN, DISP_DIO_PIN);
unsigned long previousMillis = 0;
const long interval = 1000;
int countdown = 30;

enum GameState { PLAYING, FINALE, GAME_OVER };
GameState state = PLAYING;

void stopBeam(Beam &s) {
  s.active = false;
  s.amplitude = 0;
  writeAngle(s, CENTER);
}

void resetGame() {
  stopBeam(leftBeam);
  stopBeam(rightBeam);
  clearCombo();
  countdown = 30;
  previousMillis = millis();
  state = PLAYING;
  display.print(countdown);
}

/* BUTTONS + COMBOS */
bool greenDown, blueDown, greenWas, blueWas; // green/blueWas acts as a sort of history
unsigned long lastGreenEdge = 0, lastBlueEdge = 0;
const unsigned long DEBOUNCE_MS = 25;

char comboBuf[3] = {0, 0, 0};
unsigned long comboTime[3] = {0, 0, 0};

// history of last three presses
void pushPress(char c) {
  comboBuf[0] = comboBuf[1];  comboTime[0] = comboTime[1];
  comboBuf[1] = comboBuf[2];  comboTime[1] = comboTime[2];
  comboBuf[2] = c;            comboTime[2] = millis();
}

bool matchCombo(const char *pattern) {
  for (int i = 0; i < 3; i++) if (comboBuf[i] != pattern[i]) return false;
  return (comboTime[2] - comboTime[0]) <= COMBO_WINDOW;
}

void clearCombo() {
  for (int i = 0; i < 3; i++) { comboBuf[i] = 0; comboTime[i] = 0; }
}

void checkCombos() {
  if (state == GAME_OVER) { // RESTART function
    if (matchCombo("GBG")) resetGame();
    return;
  }
  if (matchCombo("GBG")) { // green-blue-green: big shake on both
    state = FINALE;
    clearCombo();
  } else if (matchCombo("GGG")) { // triple green: hard shake on right beam
    shake(rightBeam, 1200, 45, 9);
    clearCombo();
  } else if (matchCombo("BBB")) { // triple blue: hard shake on left beam
    shake(leftBeam, 1200, 45, 9);
    clearCombo();
  }
}

/* GAME LOOP */
void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_GREEN_PIN, INPUT_PULLUP);
  pinMode(BUTTON_BLUE_PIN, INPUT_PULLUP);

  display.begin();
  display.print(countdown);

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);

  leftBeam.servo.setPeriodHertz(50);
  rightBeam.servo.setPeriodHertz(50);
  leftBeam.servo.attach(SERVO_LEFT_PIN);
  rightBeam.servo.attach(SERVO_RIGHT_PIN);
  writeAngle(leftBeam, CENTER+22.0);
  writeAngle(rightBeam, CENTER);
}

void loop() {
  unsigned long now = millis();

  /* ---- read buttons ---- */
  greenDown = !digitalRead(BUTTON_GREEN_PIN);
  blueDown  = !digitalRead(BUTTON_BLUE_PIN);

  // press edges (debounced) feed the combo detector
  if (greenDown && !greenWas && now - lastGreenEdge > DEBOUNCE_MS) {
    lastGreenEdge = now; pushPress('G'); checkCombos();
  }
  if (blueDown && !blueWas && now - lastBlueEdge > DEBOUNCE_MS) {
    lastBlueEdge = now; pushPress('B'); checkCombos();
  }

  if (state == PLAYING) {
    // holding a button keeps its servo shaking
    if (greenDown) shake(leftBeam, HOLD_MS, NORMAL_AMP, NORMAL_HZ);
    if (blueDown)  shake(rightBeam, HOLD_MS, NORMAL_AMP, NORMAL_HZ);
  }
  greenWas = greenDown;
  blueWas = blueDown;

  /* ---- countdown (non-blocking) ---- */
  if (state == PLAYING && now - previousMillis >= interval) {
    previousMillis = now;
    if (countdown > 0) {
      countdown--;
      display.print(countdown);
    }
    if (countdown == 0) {
      state = FINALE;
      shake(leftBeam, 3000, 6.0, 6);
      shake(rightBeam, 3000, 6.0, 6);
    }
  }

  /* ---- finale -> sleep ---- */
  if (state == FINALE && !leftBeam.active && !rightBeam.active) {
    state = GAME_OVER;
    writeAngle(leftBeam, CENTER+22.0);
    writeAngle(rightBeam, CENTER);
    // Nothing wakes the ESP32 from here except reset. Add
    // esp_sleep_enable_ext0_wakeup(GPIO_NUM_26, 0); if you want a button to restart.
    // esp_deep_sleep_start();
  }

  /* ---- drive servos ---- */
  updateServo(leftBeam, 22.0);
  updateServo(rightBeam, 0.0);

  delay(5);  // short and harmless; the old delay(50) was too coarse for smooth shaking
}

/*
  Credit
  https://forum.arduino.cc/t/explaination-of-struct/676032
*/
