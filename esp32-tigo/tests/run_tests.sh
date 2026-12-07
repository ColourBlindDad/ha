#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
mkdir -p build
g++ -std=c++17 -Wall -Wextra -Werror -O1 -fno-exceptions \
    -I ../components/tigo_monitor test_protocol.cpp ../components/tigo_monitor/tigo_protocol.cpp \
    -o build/test_protocol
./build/test_protocol data/issue_20_initial.bin
