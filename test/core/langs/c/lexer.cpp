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

#include "core/langs/c/lexer.hpp"
#include <catch/catch.hpp>
#include <vector>

namespace {
std::vector<pepp::tc::c::Token *> collect(pepp::tc::c::Token *head) {
  std::vector<pepp::tc::c::Token *> out;
  for (auto *t = head; t != nullptr; t = t->next) out.push_back(t);
  return out;
}
} // namespace

TEST_CASE("C lexer tokens, splicing, and spacing", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using pepp::tc::lex::TokenCategory;
  using namespace pepp::tc::c;

  SECTION("preserves at_bol, has_space, comments, and backslash-newline line numbers") {
    CompileContext ctx(DataLayout::rv32());
    Lexer lexer(ctx);
    auto toks = collect(lexer.tokenize_string("t.c", "int /* c */ x\\\n+1;\n// line\nreturn x;\n").head);
    REQUIRE(!ctx.has_errors());
    REQUIRE(toks.size() == 9);

    CHECK(toks[0]->category == TokenCategory::Ident);
    CHECK(toks[0]->text == "int");
    CHECK(toks[0]->at_bol());
    CHECK(!toks[0]->has_space());
    CHECK(toks[0]->display_line == 1);

    CHECK(toks[1]->text == "x");
    CHECK(!toks[1]->at_bol());
    CHECK(toks[1]->has_space());
    CHECK(toks[1]->display_line == 1);

    CHECK(toks[2]->is_punct(Punct::Plus));
    CHECK(!toks[2]->at_bol());
    CHECK(toks[2]->display_line == 2);

    CHECK(toks[3]->category == TokenCategory::PPNum);
    CHECK(toks[3]->text == "1");
    CHECK(toks[4]->is_punct(Punct::Semi));

    CHECK(toks[5]->text == "return");
    CHECK(toks[5]->at_bol());
    CHECK(toks[5]->display_line == 4);

    CHECK(toks[8]->category == TokenCategory::Eof);
    CHECK(toks[8]->at_bol());
  }

  SECTION("recognizes multi-char punctuators, digraphs, and keywords by standard") {
    CompileContext ctx(DataLayout::rv32());
    Lexer lexer(ctx);
    auto toks = collect(lexer.tokenize_string("p.c", "<<= >>= ... :: <: :> <% %> %: %:%:\n").head);
    REQUIRE(!ctx.has_errors());
    REQUIRE(toks.size() == 11);
    CHECK(toks[0]->is_punct(Punct::LAngle2Eq));
    CHECK(toks[1]->is_punct(Punct::RAngle2Eq));
    CHECK(toks[2]->is_punct(Punct::Dot3));
    CHECK(toks[3]->is_punct(Punct::Colon2));
    CHECK(toks[4]->is_punct(Punct::LBrack));
    CHECK(toks[5]->is_punct(Punct::RBrack));
    CHECK(toks[6]->is_punct(Punct::LCurly));
    CHECK(toks[7]->is_punct(Punct::RCurly));
    CHECK(toks[8]->is_punct(Punct::Hash));
    CHECK(toks[9]->is_punct(Punct::Hash2));
    CHECK(to_string(Punct::Hash2) == "##");
    CHECK(to_string(Punct::LBrack) == "[");

    CompileOptions c89;
    c89.std = CStd::C89;
    c89.gnu_keywords = false;
    CHECK(!classify_keyword("constexpr", c89));
    CHECK(!classify_keyword("asm", c89));
    CHECK(classify_keyword("int", c89) == Keyword::Int);
    CHECK(is_type_keyword(Keyword::Int));
    CHECK(!is_type_keyword(Keyword::Return));

    CompileOptions c23;
    c23.std = CStd::C23;
    CHECK(classify_keyword("constexpr", c23) == Keyword::Constexpr);
    CHECK(classify_keyword("_Atomic", c23) == Keyword::Atomic);
  }

  SECTION("decodes Unicode and UCN identifiers") {
    CompileContext ctx(DataLayout::rv32());
    Lexer lexer(ctx);
    auto toks = collect(lexer.tokenize_string("u.c", "foo\\u03B1 \xCF\x80\n").head);
    REQUIRE(!ctx.has_errors());
    REQUIRE(toks.size() == 3);
    CHECK(toks[0]->category == TokenCategory::Ident);
    CHECK(toks[0]->has_ucn());
    CHECK(decode_ucn_ident(ctx.arena(), *toks[0]) == "foo\xCE\xB1");
    CHECK(toks[1]->category == TokenCategory::Ident);
    CHECK(toks[1]->text == "\xCF\x80");
  }

  SECTION("encodes wide and UTF-16 strings in target endianness") {
    CompileContext pep_ctx(DataLayout::pep10());
    Lexer pep_lexer(pep_ctx);
    auto *pep_tok = pep_lexer.tokenize_string("be.c", "u\"A\" U\"A\"\n").head;
    REQUIRE(!pep_ctx.has_errors());
    CHECK(pep_tok->category == TokenCategory::String);
    CHECK(pep_tok->encoding() == LiteralEncoding::Utf16);
    CHECK(pep_tok->decoded_str == std::string_view("\x00\x41", 2));
    CHECK(pep_tok->next->encoding() == LiteralEncoding::Utf32);
    CHECK(pep_tok->next->decoded_str == std::string_view("\x00\x00\x00\x41", 4));

    CompileContext rv_ctx(DataLayout::rv32());
    Lexer rv_lexer(rv_ctx);
    auto *rv_tok = rv_lexer.tokenize_string("le.c", "u\"A\" U\"A\"\n").head;
    REQUIRE(!rv_ctx.has_errors());
    CHECK(rv_tok->decoded_str == std::string_view("\x41\x00", 2));
    CHECK(rv_tok->next->decoded_str == std::string_view("\x41\x00\x00\x00", 4));
  }

  SECTION("sign-extends char literals to target int width") {
    CompileContext pep_ctx(DataLayout::pep10());
    Lexer pep_lexer(pep_ctx);
    auto *pep_ch = pep_lexer.tokenize_string("c.c", "'\\x80'\n").head;
    REQUIRE(!pep_ctx.has_errors());
    CHECK(pep_ch->category == TokenCategory::Char);
    CHECK(pep_ch->value == 0xFF80);

    CompileContext rv_ctx(DataLayout::rv32());
    Lexer rv_lexer(rv_ctx);
    auto *rv_ch = rv_lexer.tokenize_string("c.c", "'\\x80'\n").head;
    REQUIRE(!rv_ctx.has_errors());
    CHECK(rv_ch->category == TokenCategory::Char);
    CHECK(rv_ch->value == 0x80);
  }

  SECTION("reports unclosed comments and marks unclosed strings invalid") {
    CompileContext ctx(DataLayout::rv32());
    Lexer lexer(ctx);
    (void)lexer.tokenize_string("bad.c", "/* unclosed");
    CHECK(ctx.has_errors());

    ctx.reset();
    auto *str = lexer.tokenize_string("bad2.c", "\"unclosed\nint\n").head;
    CHECK(!ctx.has_errors());
    CHECK(str->category == TokenCategory::Invalid);
    CHECK(str->lex_error() == LexError::UnclosedString);
    CHECK(str->next->text == "int");
  }
}

TEST_CASE("C integer literal typing across IP16L32 and ILP32", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;
  const auto pep = DataLayout::pep10();
  const auto rv = DataLayout::rv32();
  const CompileOptions c23;
  CompileOptions c89;
  c89.std = CStd::C89;

  auto p1 = parse_int_literal("32767", pep, c23);
  REQUIRE(p1);
  CHECK(p1->value == 32767);
  CHECK(std::get<IntKind>(p1->type) == IntKind::Int);

  auto p2 = parse_int_literal("32768", pep, c23);
  REQUIRE(p2);
  CHECK(std::get<IntKind>(p2->type) == IntKind::Long);

  auto p3 = parse_int_literal("0x8000", pep, c23);
  REQUIRE(p3);
  CHECK(std::get<IntKind>(p3->type) == IntKind::UInt);

  auto r1 = parse_int_literal("32768", rv, c23);
  REQUIRE(r1);
  CHECK(std::get<IntKind>(r1->type) == IntKind::Int);

  auto r2 = parse_int_literal("2147483648", rv, c23);
  REQUIRE(r2);
  CHECK(std::get<IntKind>(r2->type) == IntKind::LLong);

  auto bin = parse_int_literal("0b1010'0101u", rv, c23);
  REQUIRE(bin);
  CHECK(bin->value == 0xA5);
  CHECK(std::get<IntKind>(bin->type) == IntKind::UInt);

  CHECK(parse_int_literal("0b10", rv, c89));
  CHECK(parse_int_literal("08", rv, c23) == std::unexpected(IntLiteralError::InvalidDigits));
  CHECK(parse_int_literal("1''2", rv, c23) == std::unexpected(IntLiteralError::InvalidDigits));
  CHECK(parse_int_literal("1lL", rv, c23) == std::unexpected(IntLiteralError::InvalidSuffix));
  CHECK(parse_int_literal("1.5", rv, c23) == std::unexpected(IntLiteralError::NotInteger));
  CHECK(parse_int_literal("18446744073709551616", rv, c23) == std::unexpected(IntLiteralError::TooLarge));
  for (auto text : {"1ul", "1lu", "1ull", "1llu", "1uwb", "1wbu"}) CHECK(parse_int_literal(text, rv, c23));

  // A suffix skips the narrower candidates.
  auto long_decimal = parse_int_literal("2147483648l", rv, c23);
  REQUIRE(long_decimal);
  CHECK(std::get<IntKind>(long_decimal->type) == IntKind::LLong);
  auto long_hex = parse_int_literal("0x80000000l", rv, c23);
  REQUIRE(long_hex);
  CHECK(std::get<IntKind>(long_hex->type) == IntKind::ULong);

  // C89 promotes an unsuffixed decimal to unsigned long before long long.
  auto c89_decimal = parse_int_literal("2147483648", rv, c89);
  REQUIRE(c89_decimal);
  CHECK(std::get<IntKind>(c89_decimal->type) == IntKind::ULong);

  const auto bit_int_type = [&](std::string_view text) {
    auto lit = parse_int_literal(text, rv, c23);
    REQUIRE(lit);
    return std::get<BitIntType>(lit->type);
  };
  CHECK(bit_int_type("3wb") == BitIntType{3, false});
  CHECK(bit_int_type("3uwb") == BitIntType{2, true});
  CHECK(bit_int_type("0wb") == BitIntType{2, false});
  CHECK(bit_int_type("0uwb") == BitIntType{1, true});
}

// Each check asserts slimcc's result, or the C23 result where slimcc and the standard disagree.
TEST_CASE("C lexer parity with slimcc", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using pepp::tc::lex::TokenCategory;
  using namespace pepp::tc::c;

  SECTION("identifiers accept $ and absorb non-XID code points into one invalid token") {
    CompileContext ctx(DataLayout::rv32());
    Lexer lexer(ctx);
    auto dollar = collect(lexer.tokenize_string("d.c", "a$b\n").head);
    CHECK(dollar.size() == 2);
    CHECK(dollar[0]->category == TokenCategory::Ident);
    CHECK(dollar[0]->text == "a$b");

    // U+2192 is neither XID_Start nor XID_Continue.
    auto leading_invalid = collect(lexer.tokenize_string("l.c", "\xE2\x86\x92x\n").head);
    CHECK(leading_invalid.size() == 2);
    CHECK(leading_invalid[0]->category == TokenCategory::Invalid);
    CHECK(leading_invalid[0]->text == "\xE2\x86\x92x");
    CHECK(leading_invalid[0]->lex_error() == LexError::InvalidIdentifier);

    auto trailing_invalid = collect(lexer.tokenize_string("t.c", "x\xE2\x86\x92\n").head);
    CHECK(trailing_invalid.size() == 2);
    CHECK(trailing_invalid[0]->category == TokenCategory::Invalid);
    CHECK(trailing_invalid[0]->text == "x\xE2\x86\x92");
  }

  SECTION("invalid tokens defer diagnostics to the preprocessor") {
    // The token may sit in a skipped #if group.
    CompileContext ctx(DataLayout::rv32());
    Lexer lexer(ctx);
    auto toks = collect(lexer.tokenize_string("e.c", "\"\\x\" '\\x'\n").head);
    REQUIRE(toks.size() == 3);
    CHECK(toks[0]->category == TokenCategory::Invalid);
    CHECK(toks[1]->category == TokenCategory::Invalid);
    CHECK(!ctx.has_errors());
  }

  SECTION("pp-numbers absorb identifier characters and exponent signs") {
    CompileContext ctx(DataLayout::rv32());
    Lexer lexer(ctx);
    auto utf8 = collect(lexer.tokenize_string("n.c", "1\xCF\x80\n").head);
    CHECK(utf8.size() == 2);
    CHECK(utf8[0]->category == TokenCategory::PPNum);
    CHECK(utf8[0]->text == "1\xCF\x80");
    auto *ucn = lexer.tokenize_string("u.c", "1\\u00E9\n").head;
    CHECK(ucn->text == "1\\u00E9");

    auto signs = collect(lexer.tokenize_string("s.c", "1e+2 0x1p-3 1+2\n").head);
    REQUIRE(signs.size() == 6);
    CHECK(signs[0]->text == "1e+2");
    CHECK(signs[1]->text == "0x1p-3");
    CHECK(signs[2]->text == "1");
    CHECK(signs[3]->is_punct(Punct::Plus));

    // slimcc requires an alphanumeric after the digit separator, but C23 6.4.8 also allows _.
    auto separated = collect(lexer.tokenize_string("q.c", "1'_a\n").head);
    REQUIRE(separated.size() == 2);
    CHECK(separated[0]->text == "1'_a");
  }

  SECTION("character literals") {
    CompileContext rv_ctx(DataLayout::rv32());
    Lexer rv_lexer(rv_ctx);
    // slimcc rejects a non-ASCII source character in a plain character literal.
    auto *plain = rv_lexer.tokenize_string("a.c", "'\xC3\xA9'\n").head;
    CHECK(plain->category == TokenCategory::Invalid);
    // C23 6.4.4.4 requires one UTF-8 code unit, and U+00E9 needs two code units.
    auto *utf8_char = rv_lexer.tokenize_string("b.c", "u8'\xC3\xA9'\n").head;
    CHECK(utf8_char->category == TokenCategory::Invalid);
    auto *utf16_char = rv_lexer.tokenize_string("c.c", "u'\\U0001F600'\n").head;
    CHECK(utf16_char->category == TokenCategory::Invalid);
    auto *multi = rv_lexer.tokenize_string("d.c", "'ab'\n").head;
    CHECK(multi->category == TokenCategory::Char);
    CHECK(multi->value == 0x6162);
    auto *too_long = rv_lexer.tokenize_string("e.c", "'abcde'\n").head;
    CHECK(too_long->category == TokenCategory::Invalid);

    CompileContext pep_ctx(DataLayout::pep10());
    Lexer pep_lexer(pep_ctx);
    auto *pep_multi = pep_lexer.tokenize_string("f.c", "'abc'\n").head;
    CHECK(pep_multi->category == TokenCategory::Invalid);
  }

  SECTION("string literals") {
    CompileContext ctx(DataLayout::rv32());
    Lexer lexer(ctx);
    auto *ucn = lexer.tokenize_string("a.c", "\"\\u00E9\" u\"\\U0001F600\"\n").head;
    REQUIRE(ucn->category == TokenCategory::String);
    CHECK(ucn->decoded_str == "\xC3\xA9");
    REQUIRE(ucn->next->category == TokenCategory::String);
    CHECK(ucn->next->decoded_str == std::string_view("\x3D\xD8\x00\xDE", 4));

    auto *escapes = lexer.tokenize_string("f.c", "\"\\o{101}\\x{42}\\103\\u{E9}\"\n").head;
    REQUIRE(escapes->category == TokenCategory::String);
    CHECK(escapes->decoded_str == "ABC\xC3\xA9");

    // A hex escape gives one code unit, so a value past 0xFFFF cannot fit char16_t.
    auto *hex = lexer.tokenize_string("b.c", "u\"\\x10000\"\n").head;
    CHECK(hex->category == TokenCategory::Invalid);
  }

  SECTION("keywords") {
    CompileOptions c89;
    c89.std = CStd::C89;
    c89.gnu_keywords = false;
    // Underscore-prefixed spellings are keywords in every mode.
    CHECK(classify_keyword("_Bool", c89) == Keyword::Bool);
    CHECK(classify_keyword("_Static_assert", c89) == Keyword::StaticAssert);
    CHECK(classify_keyword("__asm__", c89) == Keyword::Asm);
    CHECK(classify_keyword("__inline", c89) == Keyword::Inline);

    CompileOptions gnu89;
    gnu89.std = CStd::C89;
    CHECK(classify_keyword("inline", gnu89) == Keyword::Inline);
    CHECK(classify_keyword("typeof", gnu89) == Keyword::Typeof);

    CompileOptions c23;
    CHECK(classify_keyword("__thread", c23) == Keyword::ThreadLocal);
    CHECK(classify_keyword("__alignof", c23) == Keyword::Alignof);
    CHECK(classify_keyword("__typeof_unqual__", c23) == Keyword::TypeofUnqual);
    CHECK(classify_keyword("__FUNCTION__", c23) == Keyword::Func);
    CHECK(classify_keyword("__label__", c23) == Keyword::Label);
    CHECK(classify_keyword("__auto_type", c23) == Keyword::AutoType);
    CHECK(is_type_keyword(Keyword::AutoType));
  }

  SECTION("integer literals") {
    const auto rv = DataLayout::rv32();
    const CompileOptions c23;
    CHECK(!parse_int_literal("1lul", rv, c23));
    CHECK(!parse_int_literal("1LuL", rv, c23));
    CHECK(!parse_int_literal("0x'1", rv, c23));

    auto oct = parse_int_literal("0'17", rv, c23);
    REQUIRE(oct);
    CHECK(oct->value == 15);

    CHECK(parse_int_literal("0o17", rv, c23));
    CHECK(parse_int_literal("10wb", rv, c23));
    CHECK(parse_int_literal("10uwb", rv, c23));

    // slimcc and GCC fall back to unsigned long long when no signed type fits a decimal literal.
    auto unsigned_decimal = parse_int_literal("18446744073709551615", rv, c23);
    REQUIRE(unsigned_decimal);
    CHECK(std::get<IntKind>(unsigned_decimal->type) == IntKind::ULLong);
  }

  SECTION("splices and byte-order marks keep physical rows and columns") {
    CompileContext ctx(DataLayout::rv32());
    Lexer lexer(ctx);
    auto toks = collect(lexer.tokenize_string("s.c", "int x\\\n+1;\n").head);
    REQUIRE(toks.size() == 6);
    CHECK(toks[2]->location.span.lower().row == 1);
    CHECK(toks[2]->location.span.lower().column == 0);
    CHECK(toks[1]->location.span.upper() == pepp::tc::support::Location(0, 5));

    auto *spanning = lexer.tokenize_string("a.c", "\\\nab\\\nc\n").head;
    CHECK(spanning->text == "abc");
    CHECK(spanning->location.span.lower() == pepp::tc::support::Location(1, 0));
    CHECK(spanning->location.span.upper() == pepp::tc::support::Location(2, 1));

    auto *bom = lexer.tokenize_string("b.c", "\xEF\xBB\xBFint\n").head;
    CHECK(bom->text == "int");
    CHECK(bom->has_space());
    CHECK(bom->location.span.lower().column == 3);
  }

  SECTION("lexing a reused name reads the new contents") {
    CompileContext ctx(DataLayout::rv32());
    Lexer lexer(ctx);
    (void)lexer.tokenize_string("t.c", "a\n");
    auto *tok = lexer.tokenize_string("t.c", "b\n").head;
    CHECK(tok->text == "b");
  }

  SECTION("digraphs need C94 and other characters lex as one-character punctuators") {
    CompileOptions c89;
    c89.std = CStd::C89;
    CompileContext ctx(DataLayout::rv32(), c89);
    Lexer lexer(ctx);
    auto toks = collect(lexer.tokenize_string("g.c", "<: @ \\ \n").head);
    REQUIRE(toks.size() == 5);
    CHECK(toks[0]->is_punct(Punct::LAngle));
    CHECK(toks[1]->is_punct(Punct::Colon));
    CHECK(toks[2]->is_punct(Punct::Other));
    CHECK(toks[3]->is_punct(Punct::Other));
  }
}
