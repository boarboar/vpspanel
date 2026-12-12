#pragma once

#include <Arduino.h>

#include <atomic>

// Debounces the three dashboard buttons and reports each press exactly once.
//
// Sampling runs in a tiny task of its own instead of in the display task. A
// full-screen SPI refresh blocks the display task for tens of milliseconds, and
// a tap that started and ended inside one of those refreshes used to be lost.
//
// The debouncer integrates the pin level over time instead of counting samples
// or requiring an uninterrupted stable interval. Pressed samples add their
// duration to a candidate score, released samples subtract it; a press is
// accepted after kPressMs of net pressed time and a release after kReleaseMs of
// net released time. Because the score is measured in milliseconds, a busy
// Wi-Fi stack or a long display refresh that delays the sampling task cannot
// stretch the debounce window. Contact bounce adds and subtracts roughly equal
// amounts, so it neither fires early nor keeps a released button stuck
// "pressed" -- the failure that used to swallow the next press. Releasing a
// little faster than pressing makes that recovery even more reliable.
class ButtonInput {
 public:
  // Logical roles. The physical B and C buttons can trade roles with
  // VPSPANEL_SWAP_B_C (see input_config.h), so kButtonB/kButtonC are roles,
  // not necessarily the B/C pins.
  enum : uint8_t {
    kButtonA = 1 << 0,
    kButtonB = 1 << 1,
    kButtonC = 1 << 2,
    // The physical A and B buttons are held at the same time. Reported once per
    // chord; the individual presses are suppressed while the chord is active.
    kChordAB = 1 << 3,
  };

  // Configures the pins and starts the sampling task. A button that is already
  // held during begin() must be released before it counts as a press.
  void begin();

  // Cheap, non-blocking; call it often. Returns the presses seen since the
  // previous call, even if several display refreshes happened in between.
  uint8_t poll();

 private:
  struct State {
    // Net time at the level opposite to `stable`, in milliseconds. While the
    // button is released this is the pressed time accumulated so far; while it
    // is pressed it is the released time. Measuring time instead of samples is
    // what keeps the debounce window correct when the sampling task runs late.
    int16_t score = 0;
    bool stable = false;            // debounced level
    uint32_t stableSinceMs = 0;     // when the stable level last changed
    uint32_t lastSampleMs = 0;      // when sample() last looked at this pin
  };

  static constexpr uint8_t kButtonCount = 3;
  static constexpr uint32_t kSamplePeriodMs = 2;
  // Net time a new level must accumulate before it replaces the stable one.
  // The values are time, not sample counts, so the latency stays the same
  // regardless of how often the sampling task actually gets to run. Release is
  // deliberately shorter than press: once the contacts have separated the next
  // press must be accepted promptly, and a line that is mostly quiet should
  // never stay latched as pressed.
  static constexpr int16_t kPressMs = 20;
  static constexpr int16_t kReleaseMs = 10;
  // A single delayed sample may only contribute this much. Without the cap one
  // sample after a long scheduling stall could flip the state by itself;
  // with it a press always needs at least two samples, but never the fixed ten
  // that the old 10-of-16 vote required.
  static constexpr int16_t kMaxSampleStepMs = 10;
  // Two buttons only form the A+B chord when they were pressed within this
  // window. Holding A and pressing B later must report B normally instead of
  // silently turning the pair into a chord.
  static constexpr uint32_t kChordWindowMs = 100;

  // FreeRTOS entry point and the sampler it runs; the sampler is also called
  // from poll() if the task could not be started.
  static void sampleTask(void* arg);
  void sampleLoop();
  void sample();
  static uint8_t roleFor(uint8_t index);

  State buttons_[kButtonCount];
  std::atomic<uint8_t> latched_{0};
  bool initialized_ = false;
  bool taskStarted_ = false;
  bool chordActive_ = false;
};
