#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <SPIFFS.h>
#include <ToFFilter.h>
#include <VL53L1X.h>

#include "../lib/PeopleCounter/PeopleCounter.h"

// Public include header for the PeopleCounter library.
// Usage from application code:
//   #include <PeopleCounter.h>
//   using people_counter::PeopleCounter;
//
// This header simply re-exports the main class defined in lib/PeopleCounter.

using people_counter::PeopleCounter;
