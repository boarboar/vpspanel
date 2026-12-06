#pragma once

#include <Arduino.h>

#include <atomic>

// Debounces the three dashboard buttons and reports each press exactly once.
//
// Sampling runs in a tiny task of its own instead of in the display task. A
// full-screen SPI refresh blocks the display task for tens of milliseconds, and
// a tap that started and ended inside one of those refreshes used to be lost.
//
// The debouncer keeps a short history of samples and decides by majority
// instead of requiring the pin to stay at one level without interruption. A
// press is accepted once at least kPressSamples of the last kHistoryBits
// samples read pressed; it is released once at most kReleaseSamples do. This
// still filters contact bounce, but a single noisy sample can no longer keep a
// released button stuck "pressed". With the old continuous-stability rule that
// could happen indefinitely, so the next press produced no new event until the
// line happened to be quiet for a whole debounce interval -- the "button works,
// then needs several attempts" failure.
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
    // Recent samples, newest in bit 0; a set bit means "pressed". Keeping the
    // whole history (instead of just the last level) is what makes the vote
    // tolerant of an isolated bounce or noise spike on either edge.
    uint16_t history = 0;
    bool stable = false;            // debounced level
    uint32_t stableSinceMs = 0;     // when the stable level last changed
  };

  static constexpr uint8_t kButtonCount = 3;
  static constexpr uint32_t kSamplePeriodMs = 2;
  static constexpr uint8_t kHistoryBits = 16;
  static constexpr uint16_t kHistoryMask = (1u << kHistoryBits) - 1u;
  // 10 of 16 samples (about 20 ms) must read pressed to accept a press, the
  // same latency as the old continuous-stability rule. Because the samples do
  // not have to be consecutive, a short burst of bounce or noise can no longer
  // postpone the press indefinitely.
  static constexpr uint8_t kPressSamples = 10;
  // A pressed button is released once at most 5 of the last 16 samples still
  // read pressed (about 22 ms of a released majority). The hysteresis gap
  // between the two thresholds keeps a noisy line from oscillating, while the
  // non-consecutive vote means a single spike can no longer latch the button
  // pressed and swallow every following press.
  static constexpr uint8_t kReleaseSamples = 5;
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
