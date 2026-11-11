#!/bin/sh
set -eu
cd "$(dirname "$0")"
clang -std=c11 -Wall -Wextra -Werror -O2 -pthread sandbox.c -o sandbox
timeout 15 ./sandbox

[executed on device: localhost (178c0fac-f168-48e7-8b43-b4a009310c4d)]