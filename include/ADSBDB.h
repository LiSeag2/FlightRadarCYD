#pragma once
#include "OpenSky.h"

bool adsbdbFetchType(FlightData &f, int timeoutMs = 10000);

// Route for one callsign. Only the most recent lookup is kept.
struct RouteInfo {
  char callsign[10];
  bool found;
  char from_code[5], from_city[20];
  char to_code[5],   to_city[20];
};

// Looks up the route unless it is already held. Blocks while fetching.
void adsbdbFetchRoute(const char *callsign, int timeoutMs = 5000);
// The held route for this callsign, or nullptr if there is no answer yet.
const RouteInfo *adsbdbRoute(const char *callsign);
