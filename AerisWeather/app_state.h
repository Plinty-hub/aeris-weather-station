#pragma once
#include "models.h"

struct AerisState {
  Config cfg;
  WeatherData wx;
  RuntimeState rt;
};

extern AerisState gAeris;
