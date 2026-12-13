#pragma once

// Built-in reader font families compiled into this build. The X4 (ESP32-C3)
// build sets CPR_BUILTIN_SANS=0 in platformio.ini to fit its flash: Noto Sans
// is then left out (it can be installed as an SD font). Bookerly is always in.
#ifndef CPR_BUILTIN_SANS
#define CPR_BUILTIN_SANS 1
#endif
