const fs = require("fs");
const path = require("path");

const root = path.resolve(__dirname, "..");
const stations = require(path.join(root, "src/common/stations.json"));
const messageKeys = require(path.join(root, "package.json")).pebble.messageKeys;

function writeIfChanged(relativePath, content) {
    const output = path.join(root, relativePath);
    if (!fs.existsSync(output) || fs.readFileSync(output, "utf8") !== content)
        fs.writeFileSync(output, content);
}

const header = `#pragma once

#define STATION_COUNT ${stations.length}

extern const char *const STATION_NAMES[STATION_COUNT];
int station_index(const char *name);
`;

const cSource = `// Generated from src/common/stations.json. Do not edit.
#include <string.h>
#include "stations.generated.h"

const char *const STATION_NAMES[STATION_COUNT] = {
${stations.map(station => `  ${JSON.stringify(station[0])}`).join(",\n")}
};

int station_index(const char *name) {
  for (int index = 0; index < STATION_COUNT; index++) {
    if (!strcmp(name, STATION_NAMES[index])) return index;
  }
  return -1;
}
`;

const jsStations = `// Generated from src/common/stations.json. Do not edit.
module.exports = ${JSON.stringify(stations, null, 4)};
`;

const jsProtocol = `// Generated from package.json pebble.messageKeys. Do not edit.
module.exports = ${JSON.stringify(messageKeys, null, 4)};
`;

const cProtocol = `#pragma once

// Generated from package.json pebble.messageKeys. Do not edit.
${Object.keys(messageKeys).map(key => `#define PROTOCOL_${key} ${messageKeys[key]}`).join("\n")}
`;

writeIfChanged("src/c/stations.generated.h", header);
writeIfChanged("src/c/stations.generated.c", cSource);
writeIfChanged("src/pkjs/stations.generated.js", jsStations);
writeIfChanged("src/pkjs/protocol.generated.js", jsProtocol);
writeIfChanged("src/c/protocol.generated.h", cProtocol);
