#!/bin/sh
# Baut und startet den Testlauf ohne Unreal (Linux/macOS)
cd "$(dirname "$0")" || exit 1
OUT="${1:-/tmp/vorschau}"
g++ -std=c++17 -O3 -ffast-math -fno-finite-math-only -pthread -I. vorschau.cpp ../../Source/Parcours/ParcoursCore.cpp ../../Source/Parcours/ParcoursDust.cpp -o "$OUT" && "$OUT" test
