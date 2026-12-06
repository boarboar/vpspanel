#include "infra/ButtonInput.h"

#include "config/input_config.h"

namespace {

int pinFor(uint8_t index) {
  switch (index) {
    case 0:
      return VPSPANEL_BUTTON_A_PIN;
    case 1:
      return VPSPANEL_BUTTON_B_PIN;
    default:
      return VPSPANEL_BUTTON_C_PIN;
  }
}

bool readPressed(int pin) {
  if (pin < 0) return false;
#if VPSPANEL_BUTTON_ACTIVE_LOW
  return digitalRead(pin) == LOW;
#else
  return digitalRead(pin) == HIGH;
#endif
}

}  // namespace

void ButtonInput::begin() {
  if (initialized_) return;

  const uint32_t now = millis();

  for (uint8_t i = 0; i < kButtonCount; ++i) {
    State& state = buttons_[i];
    const int pin = pinFor(i);
    if (pin < 0) {
      state.history = 0;
      state.stable = false;
      state.stableSinceMs = now;
      continue;
    }

#if VPSPANEL_BUTTON_ACTIVE_LOW
    pinMode(pin, INPUT_PULLUP);
#else
    pinMode(pin, INPUT_PULLDOWN);
#endif

    // A button that is already held during begin() is the initial state, not a
    // press. It has to be released and pressed again to generate an event.
    const bool pressed = readPressed(pin);
    state.history = pressed ? kHistoryMask : 0;
    state.stable = pressed;
    state.stableSinceMs = now;
  }

  initialized_ = true;
  taskStarted_ =
      xTaskCreate(sampleTask, "buttons", 2048, this, 2, nullptr) == pdPASS;
  if (!taskStarted_) {
    Serial.println(F("buttons: could not start sampling task"));
  }
}

void ButtonInput::sampleTask(void* arg) {
  static_cast<ButtonInput*>(arg)->sampleLoop();
}

void ButtonInput::sampleLoop() {
  for (;;) {
    sample();
    vTaskDelay(pdMS_TO_TICKS(kSamplePeriodMs));
  }
}

uint8_t ButtonInput::roleFor(uint8_t index) {
#if VPSPANEL_SWAP_B_C
  // The C button (GPIO 2) is unreliable, so the reliable GPIO 1 button takes
  // over the C role and GPIO 2 takes over the B role. Pin order is A, B, C.
  switch (index) {
    case 1:
      return kButtonC;
    case 2:
      return kButtonB;
    default:
      return kButtonA;
  }
#else
  return static_cast<uint8_t>(1u << index);
#endif
}

void ButtonInput::sample() {
  const uint32_t now = millis();
  uint8_t pressed = 0;
  uint8_t stableRoles = 0;

  for (uint8_t i = 0; i < kButtonCount; ++i) {
    const int pin = pinFor(i);
    if (pin < 0) continue;

    State& state = buttons_[i];
    const bool level = readPressed(pin);

    // Slide the sample into the history and decide by majority. A single bad
    // sample shifts the count by one instead of resetting the whole timer, so
    // noise on the release edge can no longer hold a button pressed forever.
    state.history = static_cast<uint16_t>(
        ((state.history << 1) | (level ? 1u : 0u)) & kHistoryMask);
    const uint8_t pressedSamples = static_cast<uint8_t>(
        __builtin_popcount(static_cast<unsigned>(state.history)));

    if (!state.stable && pressedSamples >= kPressSamples) {
      state.stable = true;
      state.stableSinceMs = now;
      pressed |= roleFor(i);
    } else if (state.stable && pressedSamples <= kReleaseSamples) {
      state.stable = false;
      state.stableSinceMs = now;
    }

    if (state.stable) stableRoles |= roleFor(i);
  }

  // The physical A and B buttons held together are a single chord event, not
  // two normal presses. Only a near-simultaneous press counts: if A has been
  // held for longer, a later B press is a normal B press. This keeps B
  // responsive while navigating with the other button.
  const uint8_t chordRoles = roleFor(0) | roleFor(1);
  const int32_t pressDelta = static_cast<int32_t>(buttons_[0].stableSinceMs) -
                             static_cast<int32_t>(buttons_[1].stableSinceMs);
  const bool chordTogether = pressDelta <= static_cast<int32_t>(kChordWindowMs) &&
                             pressDelta >= -static_cast<int32_t>(kChordWindowMs);
  if ((stableRoles & chordRoles) == chordRoles && chordTogether) {
    if (!chordActive_) {
      chordActive_ = true;
      pressed |= kChordAB;
    }
    pressed &= ~chordRoles;
  } else {
    chordActive_ = false;
  }

  if (pressed != 0) {
    latched_.fetch_or(pressed, std::memory_order_relaxed);
  }
}

uint8_t ButtonInput::poll() {
  if (!initialized_) begin();

  // Fallback for the (unlikely) case where the sampling task could not be
  // created: keep the buttons usable at the display task's polling rate.
  if (!taskStarted_) sample();

  return latched_.exchange(0, std::memory_order_relaxed);
}
