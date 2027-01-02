#!/bin/sh
# Replace a leading -march rv32 with -march=rv32i, since GCC accepts only the joined form. A later -march= wins.
if [ "$1" = -march ]; then shift 2; fi
exec "$GCC" -E -nostdinc -march=rv32i -mabi=ilp32 "$@"
