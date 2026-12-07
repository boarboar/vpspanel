#pragma once

// Compile-time build stamp. __DATE__ and __TIME__ are expanded by the compiler
// while preprocessing this header, so they describe the firmware build rather
// than the moment the device boots. They are exposed on the display's Info
// screen to make it easy to tell which build is running.
#define VPSPANEL_BUILD_DATE __DATE__
#define VPSPANEL_BUILD_TIME __TIME__
