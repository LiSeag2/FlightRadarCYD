#include "ADSBDB.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

bool adsbdbFetchType(FlightData &f, int timeoutMs) {
  if (f.type_fetched) return f.ac_type[0] != '\0';
  f.type_fetched = true;

  char url[80];
  snprintf(url, sizeof(url), "https://api.adsbdb.com/v0/aircraft/%s", f.icao);
  unsigned long t0 = millis();
  Serial.printf("[ADSBDB] GET %s\n", url);

  // Local WiFiClientSecure: destructor guarantees TLS context is freed on
  // every exit path — no stale state carried across calls.
  WiFiClientSecure client;
  client.setInsecure();

  DynamicJsonDocument doc(2048);
  {
    HTTPClient https;
    https.begin(client, url);
    https.setTimeout(timeoutMs);
    https.useHTTP10(true);  // clean connection close after response
    int code = https.GET();
    Serial.printf("[ADSBDB] HTTP %d in %lums\n", code, millis() - t0);
    if (code == HTTP_CODE_OK)
      deserializeJson(doc, https.getStream());
    https.end();
  }  // client destructor runs here → stop() + mbedTLS free

  JsonVariant ac = doc["response"]["aircraft"];
  if (ac.isNull()) return false;

  const char *t = ac["icao_type"]    | "";
  const char *m = ac["manufacturer"] | "";

  strncpy(f.ac_type,  t, sizeof(f.ac_type)  - 1); f.ac_type[sizeof(f.ac_type)   - 1] = '\0';
  strncpy(f.ac_maker, m, sizeof(f.ac_maker) - 1); f.ac_maker[sizeof(f.ac_maker) - 1] = '\0';

  Serial.printf("[ADSBDB] %s: %s %s\n", f.icao, m, t);
  return f.ac_type[0] != '\0';
}

static RouteInfo s_route = {};

// Copy text for the display font, which is ASCII only: each accented or other
// multi-byte character becomes a single '?'.
static void copyAscii(char *dst, size_t size, const char *src) {
  size_t n = 0;
  for (; *src && n + 1 < size; src++) {
    unsigned char c = (unsigned char)*src;
    if (c < 0x80)       dst[n++] = c;
    else if (c >= 0xC0) dst[n++] = '?';  // lead byte; continuation bytes skipped
  }
  dst[n] = '\0';
}

static void readAirport(JsonVariant a, char *code, size_t codeSize,
                        char *city, size_t citySize) {
  const char *iata = a["iata_code"] | "";
  const char *icao = a["icao_code"] | "";
  copyAscii(code, codeSize, iata[0] ? iata : icao);
  copyAscii(city, citySize, a["municipality"] | "");
}

const RouteInfo *adsbdbRoute(const char *callsign) {
  if (!s_route.callsign[0] || strcmp(s_route.callsign, callsign) != 0) return nullptr;
  return &s_route;
}

void adsbdbFetchRoute(const char *callsign, int timeoutMs) {
  if (!callsign[0] || adsbdbRoute(callsign)) return;

  char url[80];
  snprintf(url, sizeof(url), "https://api.adsbdb.com/v0/callsign/%s", callsign);
  Serial.printf("[ADSBDB] GET %s\n", url);

  WiFiClientSecure client;
  client.setInsecure();

  StaticJsonDocument<256> filter;
  JsonObject route = filter["response"].createNestedObject("flightroute");
  const char *ends[] = {"origin", "destination"};
  for (const char *end : ends) {
    JsonObject a = route.createNestedObject(end);
    a["iata_code"]    = true;
    a["icao_code"]    = true;
    a["municipality"] = true;
  }

  DynamicJsonDocument doc(1024);
  int code;
  DeserializationError err = DeserializationError::Ok;
  {
    HTTPClient https;
    https.begin(client, url);
    https.setTimeout(timeoutMs);
    https.useHTTP10(true);
    code = https.GET();
    Serial.printf("[ADSBDB] HTTP %d\n", code);
    if (code == HTTP_CODE_OK)
      err = deserializeJson(doc, https.getStream(),
                            DeserializationOption::Filter(filter));
    https.end();
  }

  // Keep real answers only (found, or 404 unknown) so failures are retried.
  if (code != HTTP_CODE_OK && code != HTTP_CODE_NOT_FOUND) return;
  if (err) return;

  s_route = {};
  strncpy(s_route.callsign, callsign, sizeof(s_route.callsign) - 1);
  JsonVariant r = doc["response"]["flightroute"];
  if (r.isNull()) return;
  readAirport(r["origin"], s_route.from_code, sizeof(s_route.from_code),
              s_route.from_city, sizeof(s_route.from_city));
  readAirport(r["destination"], s_route.to_code, sizeof(s_route.to_code),
              s_route.to_city, sizeof(s_route.to_city));
  s_route.found = s_route.from_code[0] || s_route.to_code[0];
}
