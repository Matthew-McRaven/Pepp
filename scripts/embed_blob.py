#!/usr/bin/env python3
# Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

import argparse
import hashlib
import pathlib
import sys

# Emit a binary blob as a C11 struct of char[N] string-literal fields rather than an xxd-style byte initializer list,
# avoiding per-byte AST nodes when C23 #embed (WG14 N3017) is unavailable on MSVC and GCC < 15.
# - ISO C11 6.7.9p14 lets char c[N] take an N-byte string literal without a trailing NUL, and 1-byte-aligned char
#   fields pack without padding (checked by _Static_assert).
# - MSVC C2026 caps individual string tokens at 16,380 bytes and concatenated literals at 65,535 bytes on older toolsets.
# - GCC/Clang's nonstring attribute suppresses -Wunterminated-string-initialization on exact-size char[N] fields.
# See: https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3017.htm
# See: https://learn.microsoft.com/en-us/cpp/error-messages/compiler-errors-1/compiler-error-c2026
# See: https://gcc.gnu.org/onlinedocs/gcc/Common-Variable-Attributes.html
MAX_FIELD_BYTES = 32768
TOKEN_BYTES = 1024


def escape_c_bytes(chunk: bytes) -> str:
  tokens = ['"']
  prev_qmark = False
  for b in chunk:
    if b == ord("\\"):
      tokens.append("\\\\")
      prev_qmark = False
    elif b == ord('"'):
      tokens.append('\\"')
      prev_qmark = False
    elif b == ord("?") and prev_qmark:
      tokens.append("\\?")
      prev_qmark = True
    elif 0x20 <= b <= 0x7E:
      tokens.append(chr(b))
      prev_qmark = b == ord("?")
    else:
      tokens.append(f"\\{b:03o}")
      prev_qmark = False
  tokens.append('"')
  return "".join(tokens)


def build_c_source(symbol: str, payload: bytes) -> str:
  header = "#include <stddef.h>\n#include <stdint.h>\n\n"
  if not payload:
    return (
        header
        + f"const uint8_t *const {symbol}_data = NULL;\n"
        + f"const size_t {symbol}_size = 0u;\n"
    )

  nonstring_guard = (
      "#if defined(__has_attribute)\n"
      "#if __has_attribute(nonstring)\n"
      "#define PEPP_NONSTRING __attribute__((nonstring))\n"
      "#endif\n"
      "#endif\n"
      "#ifndef PEPP_NONSTRING\n"
      "#define PEPP_NONSTRING\n"
      "#endif\n\n"
  )

  field_decls: list[str] = []
  field_inits: list[str] = []
  for idx, start in enumerate(range(0, len(payload), MAX_FIELD_BYTES)):
    field_bytes = payload[start : start + MAX_FIELD_BYTES]
    field_decls.append(f"  PEPP_NONSTRING char c{idx}[{len(field_bytes)}];")
    lines = [
        "  " + escape_c_bytes(field_bytes[pos : pos + TOKEN_BYTES])
        for pos in range(0, len(field_bytes), TOKEN_BYTES)
    ]
    field_inits.append("\n".join(lines))

  storage_name = f"{symbol}_storage"
  # TODO: when GCC in CI reaches 15 AND MSVC supports #embed, skip this literal hell and #embed directly.
  return (
      header
      + nonstring_guard
      + "static const struct {\n"
      + "\n".join(field_decls)
      + f"\n}} {storage_name} = {{\n"
      + ",\n".join(field_inits)
      + "\n};\n\n"
      + f'_Static_assert(sizeof({storage_name}) == {len(payload)}u, "embedded blob size mismatch");\n\n'
      + f"const uint8_t *const {symbol}_data = (const uint8_t *)&{storage_name};\n"
      + f"const size_t {symbol}_size = sizeof({storage_name});\n"
  )


def build_embed_source(symbol: str, input_path: pathlib.Path) -> str:
  header = "#include <stddef.h>\n#include <stdint.h>\n\n"
  if input_path.stat().st_size == 0:
    return (
        header
        + f"const uint8_t *const {symbol}_data = NULL;\n"
        + f"const size_t {symbol}_size = 0u;\n"
    )

  escaped_path = input_path.resolve().as_posix().replace("\\", "\\\\").replace('"', '\\"')
  storage_name = f"{symbol}_storage"
  # ccache before 4.14 ignores the contents of #embed files, so change the source whenever the input changes.
  digest = hashlib.sha256(input_path.read_bytes()).hexdigest()
  return (
      header
      + f"// SHA-256 of input: {digest}\n"
      + f"static const uint8_t {storage_name}[] = {{\n"
      + f'#embed "{escaped_path}"\n'
      + "};\n\n"
      + f"const uint8_t *const {symbol}_data = {storage_name};\n"
      + f"const size_t {symbol}_size = sizeof({storage_name});\n"
  )


def main() -> int:
  parser = argparse.ArgumentParser(description="Embed a binary file as a contiguous C static byte array.")
  parser.add_argument("--input", type=pathlib.Path, default=None, help="Input binary file (omit for an empty blob)")
  parser.add_argument("--output", required=True, type=pathlib.Path, help="Generated C source file")
  parser.add_argument("--symbol", required=True, help="C symbol prefix for <symbol>_data and <symbol>_size")
  parser.add_argument("--use-embed", action="store_true", help="Emit C23 #embed directive instead of string literals")
  args = parser.parse_args()

  if args.use_embed and args.input is not None:
    source = build_embed_source(args.symbol, args.input)
  else:
    payload = args.input.read_bytes() if args.input is not None else b""
    source = build_c_source(args.symbol, payload)
  encoded = source.encode("utf-8")

  if not args.output.is_file() or args.output.read_bytes() != encoded:
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(encoded)
  return 0


if __name__ == "__main__":
  sys.exit(main())
