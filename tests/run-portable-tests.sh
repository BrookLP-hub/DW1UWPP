#!/usr/bin/env sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT HUP INT TERM

"${CXX:-c++}" \
    -std=c++17 \
    -Wall -Wextra -Werror -pedantic \
    -I"$repo/native/include" \
    "$repo/tests/disc_tests.cpp" \
    "$repo/native/src/disc.cpp" \
    "$repo/native/src/hash.cpp" \
    -o "$build/disc_tests"

"$build/disc_tests"
