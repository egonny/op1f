#!/bin/sh
# Builds and runs the tests on this computer.   OPEN_FIELD=<open-field's folder> sh test/run.sh
set -e
cd "$(dirname "$0")"
c++ -std=gnu++14 -O1 -g -w -DOP1F_HOST '-Dstatic_assert(...)=' -fsanitize=address,bounds,signed-integer-overflow,integer-divide-by-zero \
    -I"${OPEN_FIELD:-../../../open-field}/module" -o unit test.cpp
./unit
