// edgetx-lint: `simulate` - run EdgeTX's own mixer on a model and check a
// scenario's expectations (schema: docs/SIMULATE.md)
#pragma once

#include <cstdio>
#include <string>
#include <vector>

struct SimOptions {
  std::string format = "text";  // text | json
  bool verbose = false;         // text: print every check, not only failures
};

// files: optional RADIO/radio.yml, exactly one model .yml, one or more
// scenario .json files (any order). Returns 0 all expectations met,
// 1 any expectation failed (or a load/lint error in an input), 2 usage error.
int simulateFiles(FILE* out, const std::vector<std::string>& files, const SimOptions& opt);
