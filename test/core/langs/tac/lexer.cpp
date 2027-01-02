/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/tac/lexer.hpp"
#include <catch/catch.hpp>
#include <limits>
#include <string>
#include <vector>
#include "fmt/format.h"
#include "lex_all.hpp"

namespace {
using pepp::tc::support::SeekableData;
using pepp::tc::tac::Lexer;

// Returns the token_repr() of each token through Eof.
std::vector<std::string> reprs(std::string text) {
  Lexer lexer{SeekableData(text)};
  std::vector<std::string> ret;
  for (const auto &token : lex_all(lexer, 100)) ret.push_back(token_repr(token));
  return ret;
}
} // namespace

TEST_CASE("IL lexer", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CHECK(reprs("{}()[]:,=+ - -> ... ; c\r\n define cmp.slt sNaN") ==
        std::vector<std::string>{"Punctuator({)", "Punctuator(})", "Punctuator(()", "Punctuator())", "Punctuator([)",
                                 "Punctuator(])", "Punctuator(:)", "Punctuator(,)", "Punctuator(=)", "Punctuator(+)",
                                 "Punctuator(-)", "Punctuator(->)", "Punctuator(...)", "Keyword(define)",
                                 "Identifier(cmp.slt)", "Identifier(sNaN)", "Eof()"});
  CHECK(reprs("%x.1 ^bb0 @f @\"a b\" \"c\" @a+4 @a-4 !t $stack.0") ==
        std::vector<std::string>{"ValueId(x.1)", "CaretId(bb0)", "SymbolRefId(f)", "SymbolRefId(a b)",
                                 "StringLiteral(c)", "SymbolRefId(a)", "Punctuator(+)", "IntegerConstant(4)",
                                 "SymbolRefId(a)", "IntegerConstant(-4)", "TypeAlias(t)", "DollarId(stack.0)",
                                 "Eof()"});
  CHECK(reprs("2 -0 1.5 -1e+16 Inf -Inf NaN NaN:0x1 -sNaN:0x1") ==
        std::vector<std::string>{"IntegerConstant(2)", "IntegerConstant(-0)", "Float(1.5)", "Float(-1e+16)",
                                 "Float(Inf)", "Float(-Inf)", "Float(NaN)", "Float(NaN:0x1)", "Float(-sNaN:0x1)",
                                 "Eof()"});
  CHECK(reprs("18446744073709551616 ! \u00e9 % x") == std::vector<std::string>{"Invalid(18446744073709551616)",
                                                                               "Invalid(!)", "Invalid(\u00e9)",
                                                                               "Invalid(%)", "Keyword(x)", "Eof()"});
  CHECK(reprs("\"a\\q\" x\n@\"b\ny") ==
        std::vector<std::string>{"Invalid(\"a\\q\" x)", "Invalid(@\"b)", "Identifier(y)", "Eof()"});

  const std::string numbers = "-4 18446744073709551615";
  Lexer integers{SeekableData(numbers)};
  CHECK(integers.next_token()->value == static_cast<u64>(-4));
  CHECK(integers.next_token()->value == std::numeric_limits<u64>::max());
  // string_value() must recover these characters from fmt's {:?} escapes.
  const std::string raw = "q\"\\\n\t\r\x01\x7f\xff\u00e9\u200b\U000e0001";
  const std::string escaped = fmt::format("{0:?} @{0:?}", raw);
  Lexer strings{SeekableData(escaped)};
  CHECK(strings.next_token()->string_value() == raw);
  CHECK(strings.next_token()->string_value() == raw);
}
