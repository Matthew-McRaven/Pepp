#!/bin/sh
# Replace the -march rv32 that starts each descriptor, since GCC accepts only the joined -march=rv32i.
shift 2
exec "$GCC" -E -nostdinc -march=rv32i -mabi=ilp32 "$@"
