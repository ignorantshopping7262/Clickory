#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
for source in settings engine; do
  g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined "tests/${source}_tests.cpp" -o "build/${source}_tests"
  "build/${source}_tests"
done
