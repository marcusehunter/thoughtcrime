#!/usr/bin/env bash

echo "thoughtCrime and MoPS (Ministry of Psychoacoustic Reasoning) Build Script"
echo "Copyright (c) 2026 - Eternity, Marcus "Vũ" Edwin Hunter. All rights reserved"
echo ""
echo "[ BEGIN COMPILATION ]"
rm -rf build

cmake -S . -B build

cmake --build build