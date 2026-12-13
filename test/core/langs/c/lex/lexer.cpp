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

#include "core/langs/c/lex/escape.hpp"
#include "core/langs/c/lex/int_literal.hpp"
#include "core/langs/c/lex/keywords.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include <catch/catch.hpp>
#include <vector>

namespace {
using namespace pepp::tc::c;

// Returns the tokens of a text, ending in Eof.
std::vector<Token> tokenize(CompileContext &ctx, Lexer &lexer, std::string_view text) {
  lexer.open(text, ctx.long_arena());
  // Allow one token per input byte, a synthesized final newline, and EOF.
  const auto max_tokens = text.size() + 2;
  std::vector<Token> out;
  do {
    REQUIRE(out.size() < max_tokens);
    out.push_back(*lexer.next_token());
    CHECK(lexer.cursor().select().empty());
  } while (!out.back().is_eof());
  return out;
}
} // namespace

TEST_CASE("C extended identifier code points", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using pepp::tc::c::is_extended_ident_continue;
  using pepp::tc::c::is_extended_ident_start;

  CHECK(is_extended_ident_start(U'\u03B1'));
  CHECK(is_extended_ident_start(U'\u221E'));
  CHECK(!is_extended_ident_start(U'\u0301'));
  CHECK(!is_extended_ident_start(U'\u00B2'));

  CHECK(is_extended_ident_continue(U'\u03B1'));
  CHECK(is_extended_ident_continue(U'\u221E'));
  CHECK(is_extended_ident_continue(U'\u0301'));
  CHECK(is_extended_ident_continue(U'\u00B2'));
}

TEST_CASE("C lexer tokens, splicing, and spacing", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using pepp::tc::lex::TokenCategory;
  using pepp::tc::support::Location;
  using namespace pepp::tc::c;

  SECTION("preserves at_bol, has_space, comments, and backslash-newline line numbers") {
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    auto toks = tokenize(ctx, lexer, "int /* c */ x\\\n+1;\n// line\nreturn x;\n");
    REQUIRE(!ctx.has_errors());
    REQUIRE(toks.size() == 9);

    CHECK(toks[0].category == TokenCategory::Ident);
    CHECK(toks[0].text == "int");
    CHECK(toks[0].at_bol());
    CHECK(!toks[0].has_space());
    CHECK(toks[0].location.physical_line() == 1);

    CHECK(toks[1].text == "x");
    CHECK(!toks[1].at_bol());
    CHECK(toks[1].has_space());
    CHECK(toks[1].location.physical_line() == 1);

    CHECK(toks[2].is_punct(Punct::Plus));
    CHECK(!toks[2].at_bol());
    CHECK(toks[2].location.physical_line() == 2);

    CHECK(toks[3].is_category(CCategory::PPNum));
    CHECK(toks[3].text == "1");
    CHECK(toks[4].is_punct(Punct::Semi));

    CHECK(toks[5].text == "return");
    CHECK(toks[5].at_bol());
    CHECK(toks[5].location.physical_line() == 4);

    CHECK(toks[8].is_eof());
    CHECK(toks[8].at_bol());
  }

  SECTION("comment trivia preserves leading flags and counts surviving newlines") {
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    const auto toks = tokenize(ctx, lexer, "x/**//**/\v\fy/*\n*/#// discard\\\ncontinued\nz");
    REQUIRE(!ctx.has_errors());
    REQUIRE(toks.size() == 5);

    CHECK(toks[0].text == "x");
    CHECK(toks[0].at_bol());
    CHECK(!toks[0].has_space());
    CHECK(toks[1].text == "y");
    CHECK(!toks[1].at_bol());
    CHECK(toks[1].has_space());
    CHECK(toks[2].is_punct(Punct::Hash));
    CHECK(!toks[2].at_bol());
    CHECK(toks[2].has_space());
    CHECK(toks[3].text == "z");
    CHECK(toks[3].at_bol());
    CHECK(!toks[3].has_space());
    CHECK(toks[3].location.span.lower() == Location(3, 0));
    CHECK(lexer.cursor().location() == Location(3, 0));
  }

  SECTION("recognizes multi-char punctuators, digraphs, and keywords by standard") {
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    auto toks = tokenize(ctx, lexer, "<<= >>= ... :: <: :> <% %> %: %:%:\n");
    REQUIRE(!ctx.has_errors());
    REQUIRE(toks.size() == 11);
    CHECK(toks[0].is_punct(Punct::LAngle2Eq));
    CHECK(toks[1].is_punct(Punct::RAngle2Eq));
    CHECK(toks[2].is_punct(Punct::Dot3));
    CHECK(toks[3].is_punct(Punct::Colon2));
    CHECK(toks[4].is_punct(Punct::LBrack));
    CHECK(toks[5].is_punct(Punct::RBrack));
    CHECK(toks[6].is_punct(Punct::LCurly));
    CHECK(toks[7].is_punct(Punct::RCurly));
    CHECK(toks[8].is_punct(Punct::Hash));
    CHECK(toks[9].is_punct(Punct::Hash2));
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
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    auto toks = tokenize(ctx, lexer, "foo\\u03B1 \xCF\x80\n");
    REQUIRE(!ctx.has_errors());
    REQUIRE(toks.size() == 3);
    CHECK(toks[0].category == TokenCategory::Ident);
    CHECK(toks[0].has_ucn());
    CHECK(decode_ucn_ident(ctx.long_arena(), toks[0]) == "foo\xCE\xB1");
    CHECK(toks[1].category == TokenCategory::Ident);
    CHECK(toks[1].text == "\xCF\x80");
  }

  SECTION("encodes wide and UTF-16 strings in target endianness") {
    CompileContext pep_ctx(pep10());
    Lexer pep_lexer(pep_ctx);
    const auto pep_tok = tokenize(pep_ctx, pep_lexer, "u\"A\" U\"A\"\n");
    REQUIRE(!pep_ctx.has_errors());
    CHECK(pep_tok[0].category == TokenCategory::String);
    CHECK(pep_tok[0].encoding() == LiteralEncoding::Utf16);
    CHECK(pep_tok[0].decoded_str == std::string_view("\x00\x41", 2));
    CHECK(pep_tok[1].encoding() == LiteralEncoding::Utf32);
    CHECK(pep_tok[1].decoded_str == std::string_view("\x00\x00\x00\x41", 4));

    CompileContext rv_ctx(rv32());
    Lexer rv_lexer(rv_ctx);
    const auto rv_tok = tokenize(rv_ctx, rv_lexer, "u\"A\" U\"A\"\n");
    REQUIRE(!rv_ctx.has_errors());
    CHECK(rv_tok[0].decoded_str == std::string_view("\x41\x00", 2));
    CHECK(rv_tok[1].decoded_str == std::string_view("\x41\x00\x00\x00", 4));
  }

  SECTION("sign-extends char literals to target int width") {
    CompileContext pep_ctx(pep10());
    Lexer pep_lexer(pep_ctx);
    const auto pep_ch = tokenize(pep_ctx, pep_lexer, "'\\x80'\n");
    REQUIRE(!pep_ctx.has_errors());
    CHECK(pep_ch[0].category == TokenCategory::Char);
    CHECK(pep_ch[0].value == 0xFF80);

    CompileContext rv_ctx(rv32());
    Lexer rv_lexer(rv_ctx);
    const auto rv_ch = tokenize(rv_ctx, rv_lexer, "'\\x80'\n");
    REQUIRE(!rv_ctx.has_errors());
    CHECK(rv_ch[0].category == TokenCategory::Char);
    CHECK(rv_ch[0].value == 0x80);
  }

  SECTION("reports unclosed comments and marks unclosed strings invalid") {
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    const auto toks = tokenize(ctx, lexer, "x\\\n \t/* open\nend");
    REQUIRE(toks.size() == 2);
    CHECK(toks[0].text == "x");
    CHECK(toks[1].at_bol());
    CHECK(toks[1].has_space());
    REQUIRE(ctx.diagnostics().count() == 1);
    const auto diagnostic = ctx.diagnostics().begin();
    CHECK(diagnostic->first.span.lower() == Location(1, 2));
    CHECK(diagnostic->first.span.upper() == Location(2, 4));
    CHECK(diagnostic->second.message == "unclosed block comment");
    CHECK(lexer.cursor().location() == Location(2, 0));

    const auto *eof = lexer.next_token();
    CHECK(eof->is_eof());
    CHECK(eof->location.span.lower() == toks[1].location.span.lower());
    CHECK(lexer.cursor().select().empty());
    CHECK(ctx.diagnostics().count() == 1);

    ctx.reset();
    const auto str = tokenize(ctx, lexer, "\"unclosed\nint\n");
    CHECK(!ctx.has_errors());
    CHECK(str[0].category == TokenCategory::Invalid);
    CHECK(str[0].lex_error() == LexError::UnclosedString);
    CHECK(str[1].text == "int");
  }
}

TEST_CASE("C integer literal typing across IP16L32 and ILP32", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;
  const auto pep = pep10();
  const auto rv = rv32();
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
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    auto dollar = tokenize(ctx, lexer, "a$b\n");
    CHECK(dollar.size() == 2);
    CHECK(dollar[0].category == TokenCategory::Ident);
    CHECK(dollar[0].text == "a$b");

    // U+2192 is neither XID_Start nor XID_Continue.
    auto leading_invalid = tokenize(ctx, lexer, "\xE2\x86\x92x\n");
    CHECK(leading_invalid.size() == 2);
    CHECK(leading_invalid[0].category == TokenCategory::Invalid);
    CHECK(leading_invalid[0].text == "\xE2\x86\x92x");
    CHECK(leading_invalid[0].lex_error() == LexError::InvalidIdentifier);

    auto trailing_invalid = tokenize(ctx, lexer, "x\xE2\x86\x92\n");
    CHECK(trailing_invalid.size() == 2);
    CHECK(trailing_invalid[0].category == TokenCategory::Invalid);
    CHECK(trailing_invalid[0].text == "x\xE2\x86\x92");
  }

  SECTION("invalid tokens defer diagnostics to the preprocessor") {
    // The token may sit in a skipped #if group.
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    auto toks = tokenize(ctx, lexer, "\"\\x\" '\\x'\n");
    REQUIRE(toks.size() == 3);
    CHECK(toks[0].category == TokenCategory::Invalid);
    CHECK(toks[1].category == TokenCategory::Invalid);
    CHECK(!ctx.has_errors());
  }

  SECTION("pp-numbers absorb identifier characters and exponent signs") {
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    auto utf8 = tokenize(ctx, lexer, "1\xCF\x80\n");
    CHECK(utf8.size() == 2);
    CHECK(utf8[0].is_category(CCategory::PPNum));
    CHECK(utf8[0].text == "1\xCF\x80");
    const auto ucn = tokenize(ctx, lexer, "1\\u00E9\n");
    CHECK(ucn[0].text == "1\\u00E9");

    auto signs = tokenize(ctx, lexer, "1e+2 0x1p-3 1+2\n");
    REQUIRE(signs.size() == 6);
    CHECK(signs[0].text == "1e+2");
    CHECK(signs[1].text == "0x1p-3");
    CHECK(signs[2].text == "1");
    CHECK(signs[3].is_punct(Punct::Plus));

    // slimcc requires an alphanumeric after the digit separator, but C23 6.4.8 also allows _.
    auto separated = tokenize(ctx, lexer, "1'_a\n");
    REQUIRE(separated.size() == 2);
    CHECK(separated[0].text == "1'_a");
  }

  SECTION("character literals") {
    CompileContext rv_ctx(rv32());
    Lexer rv_lexer(rv_ctx);
    // slimcc rejects a non-ASCII source character in a plain character literal.
    const auto plain = tokenize(rv_ctx, rv_lexer, "'\xC3\xA9'\n");
    CHECK(plain[0].category == TokenCategory::Invalid);
    // C23 6.4.4.4 requires one UTF-8 code unit, and U+00E9 needs two code units.
    const auto utf8_char = tokenize(rv_ctx, rv_lexer, "u8'\xC3\xA9'\n");
    CHECK(utf8_char[0].category == TokenCategory::Invalid);
    const auto utf16_char = tokenize(rv_ctx, rv_lexer, "u'\\U0001F600'\n");
    CHECK(utf16_char[0].category == TokenCategory::Invalid);
    const auto multi = tokenize(rv_ctx, rv_lexer, "'ab'\n");
    CHECK(multi[0].category == TokenCategory::Char);
    CHECK(multi[0].value == 0x6162);
    const auto too_long = tokenize(rv_ctx, rv_lexer, "'abcde'\n");
    CHECK(too_long[0].category == TokenCategory::Invalid);

    CompileContext pep_ctx(pep10());
    Lexer pep_lexer(pep_ctx);
    const auto pep_multi = tokenize(pep_ctx, pep_lexer, "'abc'\n");
    CHECK(pep_multi[0].category == TokenCategory::Invalid);
  }

  SECTION("string literals") {
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    const auto ucn = tokenize(ctx, lexer, "\"\\u00E9\" u\"\\U0001F600\"\n");
    REQUIRE(ucn[0].category == TokenCategory::String);
    CHECK(ucn[0].decoded_str == "\xC3\xA9");
    REQUIRE(ucn[1].category == TokenCategory::String);
    CHECK(ucn[1].decoded_str == std::string_view("\x3D\xD8\x00\xDE", 4));

    const auto escapes = tokenize(ctx, lexer, "\"\\o{101}\\x{42}\\103\\u{E9}\"\n");
    REQUIRE(escapes[0].category == TokenCategory::String);
    CHECK(escapes[0].decoded_str == "ABC\xC3\xA9");

    // A hex escape gives one code unit, so a value past 0xFFFF cannot fit char16_t.
    const auto hex = tokenize(ctx, lexer, "u\"\\x10000\"\n");
    CHECK(hex[0].category == TokenCategory::Invalid);
  }

  SECTION("keywords") {
    CompileOptions c89;
    c89.std = CStd::C89;
    c89.gnu_keywords = false;
    // Underscore-prefixed keywords are reserved in every mode.
    CHECK(classify_keyword("_Bool", c89) == Keyword::Bool);
    CHECK(classify_keyword("_Static_assert", c89) == Keyword::StaticAssert);
    CHECK(classify_keyword("__asm__", c89) == Keyword::Asm);
    CHECK(classify_keyword("__inline", c89) == Keyword::Inline);

    CompileOptions gnu89;
    gnu89.std = CStd::C89;
    CHECK(classify_keyword("asm", gnu89) == Keyword::Asm);
    CHECK(classify_keyword("inline", gnu89) == Keyword::Inline);
    CHECK(classify_keyword("typeof", gnu89) == Keyword::Typeof);

    CompileOptions c23;
    c23.gnu_keywords = false;
    CHECK(!classify_keyword("asm", c23));
    CHECK(classify_keyword("typeof", c23) == Keyword::Typeof);
    CHECK(classify_keyword("__thread", c23) == Keyword::ThreadLocal);
    CHECK(classify_keyword("__alignof", c23) == Keyword::Alignof);
    CHECK(classify_keyword("__typeof_unqual__", c23) == Keyword::TypeofUnqual);
    CHECK(classify_keyword("__FUNCTION__", c23) == Keyword::Func);
    CHECK(classify_keyword("__label__", c23) == Keyword::Label);
    CHECK(classify_keyword("__auto_type", c23) == Keyword::AutoType);
    CHECK(is_type_keyword(Keyword::AutoType));
  }

  SECTION("integer literals") {
    const auto rv = rv32();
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

  SECTION("a token spanning a splice keeps its spelling and physical endpoints") {
    using pepp::tc::support::Location;
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    const auto file = ctx.sources().find_or_add("spliced.c");
    REQUIRE(ctx.sources().set_contents(file, "\\\nab\\\nc\n"));
    lexer.open(file);
    const auto &token = *lexer.next_token();
    CHECK(token.text == "abc");
    CHECK(token.location.file == file);
    CHECK(token.location.span.lower() == Location(1, 0));
    CHECK(token.location.span.upper() == Location(2, 1));
    CHECK(lexer.cursor().location() == Location(0, 3));
    CHECK(lexer.view({Location(0, 0), Location(0, 3)}) == token.text);

    const auto &eof = *lexer.next_token();
    REQUIRE(eof.is_eof());
    CHECK(eof.text.empty());
    CHECK(eof.location.file == file);
    CHECK(eof.location.span.lower() == Location(3, 0));
    CHECK(eof.location.span.upper() == Location(3, 0));

    lexer.open("generated", ctx.short_arena());
    const auto &generated = *lexer.next_token();
    CHECK(generated.text == "generated");
    CHECK_FALSE(generated.location.file);
  }

  SECTION("a byte-order mark counts as whitespace") {
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    const auto toks = tokenize(ctx, lexer, "\xEF\xBB\xBFint\n");
    REQUIRE(toks.size() == 2);
    CHECK(toks[0].text == "int");
    CHECK(toks[0].has_space());
  }

  SECTION("lexing again reads the new text") {
    CompileContext ctx(rv32());
    Lexer lexer(ctx);
    lexer.open("\n a c\n", ctx.long_arena());
    const auto *first = lexer.next_token();
    CHECK(lexer.input_remains());
    CHECK(lexer.cursor().location() == pepp::tc::support::Location(1, 2));
    CHECK(lexer.cursor().select().empty());

    const auto second = tokenize(ctx, lexer, "b\n");
    REQUIRE(second.size() == 2);
    CHECK(first->text == "a");
    CHECK(second[0].text == "b");
    CHECK(second[0].at_bol());
    CHECK(!second[0].has_space());
    CHECK(lexer.cursor().location() == pepp::tc::support::Location(1, 0));
  }

  SECTION("digraphs need C94 and other characters lex as one-character punctuators") {
    CompileOptions c89;
    c89.std = CStd::C89;
    CompileContext ctx(rv32(), c89);
    Lexer lexer(ctx);
    auto toks = tokenize(ctx, lexer, "<: @ \\ \n");
    REQUIRE(toks.size() == 5);
    CHECK(toks[0].is_punct(Punct::LAngle));
    CHECK(toks[1].is_punct(Punct::Colon));
    CHECK(toks[2].is_punct(Punct::Other));
    CHECK(toks[3].is_punct(Punct::Other));
  }
}

TEST_CASE("C lexer gives equal identifiers one ID", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;
  CompileContext ctx(rv32());
  Lexer lexer(ctx);
  const auto toks = tokenize(ctx, lexer, "foo bar foo");
  REQUIRE(toks.size() == 4);
  CHECK(toks[0].ident_id() == toks[2].ident_id());
  CHECK(toks[0].ident_id() != toks[1].ident_id());
  CHECK(ctx.idents().text(toks[1].ident_id()) == "bar");
}

TEST_CASE("C context pre-interns reserved names and keywords",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;
  CompileContext ctx(rv32());
  const CompileOptions options;
  const auto defined_id = ctx.idents().find("defined");
  CHECK(defined_id);
  CHECK(defined_id == id_of(ReservedIdent::Defined));
  CHECK(ctx.idents().text(defined_id) == "defined");
  const auto missing_id = ctx.idents().find("not_interned");
  CHECK(!missing_id);
  CHECK(ctx.idents().text(missing_id).empty());
  CHECK(!ctx.keywords().classify(missing_id, options));
  CHECK(ctx.keywords().classify(ctx.idents().find("_Alignas"), options) == Keyword::Alignas);

  // A directive name that is also a keyword keeps its reserved ID.
  const auto else_id = ctx.idents().intern("else");
  CHECK(else_id == id_of(ReservedIdent::Else));
  CHECK(ctx.keywords().classify(else_id, options) == Keyword::Else);
  CHECK(ctx.keywords().classify(ctx.idents().intern("int"), options) == Keyword::Int);
  CHECK(!ctx.keywords().classify(ctx.idents().intern("include"), options));
  CHECK(!ctx.keywords().classify(ctx.idents().intern("not_a_keyword"), options));
  // Compare both keyword lookups in C89 and C23.
  CompileOptions c89;
  c89.std = CStd::C89;
  for (const char *text : {"constexpr", "__asm__", "typeof", "inline", "while"}) {
    const auto id = ctx.idents().intern(text);
    for (const auto &opts : {options, c89})
      CHECK(ctx.keywords().classify(id, opts) == classify_keyword(text, opts));
  }
}

TEST_CASE("C lexer interns over-long identifiers", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;
  CompileContext ctx(rv32());
  Lexer lexer(ctx);
  const std::string name(70000, 'a');
  const auto toks = tokenize(ctx, lexer, name);
  REQUIRE(toks.size() == 2);
  CHECK(toks[0].category == pepp::tc::lex::TokenCategory::Ident);
  CHECK(ctx.idents().text(toks[0].ident_id()) == name);
}
