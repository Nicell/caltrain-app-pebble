// Generated from src/common/stations.json. Do not edit.
#include <string.h>
#include "stations.generated.h"

const char *const STATION_NAMES[STATION_COUNT] = {
  "San Francisco",
  "22nd Street",
  "Bayshore",
  "South San Francisco",
  "San Bruno",
  "Millbrae Transit Center",
  "Broadway",
  "Burlingame",
  "San Mateo",
  "Hayward Park",
  "Hillsdale",
  "Belmont",
  "San Carlos",
  "Redwood City",
  "Menlo Park",
  "Palo Alto",
  "Stanford",
  "California Ave.",
  "San Antonio",
  "Mountain View",
  "Sunnyvale",
  "Lawrence",
  "Santa Clara",
  "College Park",
  "San Jose Diridon",
  "Tamien",
  "Capitol",
  "Blossom Hill",
  "Morgan Hill",
  "San Martin",
  "Gilroy"
};

int station_index(const char *name) {
  for (int index = 0; index < STATION_COUNT; index++) {
    if (!strcmp(name, STATION_NAMES[index])) return index;
  }
  return -1;
}
