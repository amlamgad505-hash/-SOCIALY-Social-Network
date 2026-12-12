#!/usr/bin/env bash
# Linux / macOS build:  bash build.sh   then   ./build/socialy_server --demo
set -e
cd "$(dirname "$0")"; mkdir -p build
[ -f build/sqlite3.o ] || cc -O2 -DSQLITE_THREADSAFE=1 -c third_party/sqlite3.c -o build/sqlite3.o
c++ -std=c++17 -O2 -Wall -Wextra server/main.cpp core/SocialNetwork.cpp build/sqlite3.o -o build/socialy_server -lpthread -ldl
c++ -std=c++17 -O2 core/SocialNetwork.cpp tests/test_core.cpp -o build/socialy_tests
c++ -std=c++17 -O2 core/SocialNetwork.cpp cli/main_cli.cpp -o build/socialy_cli
./build/socialy_tests
echo "Build OK. Start with: ./build/socialy_server --demo   (then open http://localhost:8080)"
