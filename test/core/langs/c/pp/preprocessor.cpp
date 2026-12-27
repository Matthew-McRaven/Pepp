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

#include <algorithm>
#include <catch/catch.hpp>
#include <cstring>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/c/pp/preprocessed_writer.hpp"

namespace {

using namespace pepp::tc;
using namespace pepp::tc::c;

// Returns the diagnostics of ctx sorted by file, then position.
std::vector<Diagnostic> diagnostics_of(const CompileContext &ctx) {
  std::vector<Diagnostic> out;
  for (const auto &[where, diagnostic] : ctx.diagnostics()) out.push_back(diagnostic);
  return out;
}

// Returns the remaining output of the preprocessor, excluding Eof.
std::vector<Token> drain(Preprocessor &pp) {
  std::vector<Token> out;
  for (const Token *tok = pp.next_token(); !tok->is_eof(); tok = pp.next_token()) out.push_back(*tok);
  return out;
}

std::vector<Token> preprocess_file(Preprocessor &pp, std::string_view path) {
  CAPTURE(path);
  const auto opened = pp.open_file(path);
  REQUIRE(opened.has_value());
  return drain(pp);
}

std::vector<Token> preprocess_string(Preprocessor &pp, std::string name, std::string contents) {
  CAPTURE(name);
  const auto opened = pp.open_string(std::move(name), std::move(contents));
  REQUIRE(opened.has_value());
  return drain(pp);
}

std::vector<std::string> token_texts(const std::vector<Token> &tokens) {
  std::vector<std::string> out;
  for (const auto &tok : tokens) out.emplace_back(tok.text);
  return out;
}

std::vector<std::string> pp_tokens(std::string_view src, DataLayout layout = rv32_data_layout(),
                                   CompileOptions opts = {}) {
  CompileContext ctx(layout, std::move(opts));
  Preprocessor pp(ctx);
  auto list = preprocess_string(pp, "test.c", std::string(src));
  CHECK(!ctx.has_errors());
  return token_texts(list);
}

} // namespace

TEST_CASE("C Preprocessor predefined macros reflect target layout and standard",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  SECTION("Pep/10 IP16L32 big-endian target without atomics") {
    const auto toks = pp_tokens("__pep10__ __BYTE_ORDER__ __SIZEOF_INT__ __SIZEOF_POINTER__ __STDC_NO_ATOMICS__"
                                " __STDC_EMBED_NOT_FOUND__ __STDC_EMBED_FOUND__ __STDC_EMBED_EMPTY__",
                                pep10_data_layout());
    CHECK(toks == std::vector<std::string>{"1", "4321", "2", "2", "1", "0", "1", "2"});
  }

  SECTION("RV32 ILP32 little-endian target with atomics") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    CHECK(pp.is_defined("__riscv"));
    CHECK(pp.is_defined("__riscv_xlen"));
    CHECK(!pp.is_defined("__STDC_NO_ATOMICS__"));
    auto list = preprocess_string(pp, "rv.c", "__riscv __riscv_xlen __BYTE_ORDER__ __SIZEOF_INT__ __SIZEOF_POINTER__");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list) == std::vector<std::string>{"1", "32", "1234", "4", "4"});
  }

  SECTION("target macros follow the architecture, not the type sizes") {
    // Big-endian with a 2-byte int matches Pep/10, so only arch may select the target.
    DataLayout layout = rv32_data_layout();
    layout.byte_order = bits::Order::BigEndian;
    layout.int_t = {2, 2};
    CompileContext ctx(layout);
    Preprocessor pp(ctx);
    CHECK(pp.is_defined("__riscv"));
    CHECK(!pp.is_defined("__pep10__"));
  }

  SECTION("C standard version and CLI -D definitions") {
    CompileOptions opts;
    opts.std = CStd::C23;
    CompileContext ctx(rv32_data_layout(), opts);
    Preprocessor pp(ctx);
    pp.define("FLAG");
    pp.define("EMPTY=");
    pp.define("caf\\u00e9=42==42");
    pp.define("na\u00efve");
    CHECK(pp.is_defined("EMPTY"));
    CHECK(pp.is_defined("caf\u00e9"));
    CHECK(pp.is_defined("na\\u00efve"));
    const auto list = preprocess_string(pp, "std.c", "__STDC_VERSION__ FLAG EMPTY caf\u00e9 na\\u00efve");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list) == std::vector<std::string>{"202311L", "1", "42", "==", "42", "1"});

    pp.undef("caf\u00e9");
    pp.undef("na\\u00efve");
    CHECK_FALSE(pp.is_defined("caf\u00e9"));
    CHECK_FALSE(pp.is_defined("na\\u00efve"));

    const auto ident_count = ctx.idents().size();
    CHECK_FALSE(pp.is_defined("r\\u00e9sum\\u00e9"));
    pp.undef("r\\u00e9sum\\u00e9");
    CHECK(ctx.idents().size() == ident_count);
  }
}

TEST_CASE("C Preprocessor macro expansion, stringize, paste, and variadics",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  SECTION("a universal character name and its UTF-8 form define and expand the same macro") {
    const auto toks = pp_tokens(
        "#define caf\\u00e9 1\n"
        "#define na\u00efve 2\n"
        "caf\u00e9 na\\u00efve\n");
    CHECK(toks == std::vector<std::string>{"1", "2"});
  }

  SECTION("stringizing separates tokens across a line break") {
    CHECK(pp_tokens("#define STR(x) #x\nSTR((1,\n2))\n") == std::vector<std::string>{"\"(1, 2)\""});
  }

  SECTION("stringizing preserves the spelling of a digraph and a stray character") {
    CHECK(pp_tokens("#define STR(x) #x\nSTR(<:) STR([) STR(@ \\n)\n") ==
          std::vector<std::string>{"\"<:\"", "\"[\"", "\"@ \\n\""});
  }

  SECTION("nested calls expand during argument prescan") {
    CHECK(pp_tokens("#define F(x) x\nF(F(1)) F()\n") == std::vector<std::string>{"1"});
  }

  SECTION("the last replacement token remains ineligible across lookahead") {
    CHECK(pp_tokens("#define F(x) bar x\nF(F) (2) F(3)\n") ==
          std::vector<std::string>{"bar", "F", "(", "2", ")", "bar", "3"});
  }

  SECTION("commas split arguments only outside parentheses and before the variable arguments") {
    CHECK(pp_tokens("#define F(a, b, ...) a b __VA_ARGS__\nF((x, y),, __COUNTER__, z)\n") ==
          std::vector<std::string>{"(", "x", ",", "y", ")", "0", ",", "z"});
  }

  SECTION("GNU comma elision supports named variadic arguments") {
    CHECK(pp_tokens("#define GLOG(fmt, args...) g(fmt, ## args)\nGLOG(\"c\") GLOG(\"d\", 3)\n") ==
          std::vector<std::string>{"g", "(", "\"c\"", ")", "g", "(", "\"d\"", ",", "3", ")"});
  }

  SECTION("expansion preserves which hashes can start directives") {
    CHECK(pp_tokens("%:define H %:\nH define X 1\nX\n%:define X 2\nX\n") ==
          std::vector<std::string>{"%:", "define", "X", "1", "X", "2"});
    CHECK(pp_tokens("#define E\nE # define X 1\nX E\n#define X 2\nX\n") ==
          std::vector<std::string>{"#", "define", "X", "1", "X", "2"});
  }

  SECTION("__VA_OPT__ tests the expanded variable arguments") {
    CHECK(pp_tokens("#define E\n#define F(...) a __VA_OPT__(b(c, d) e) f\nF(E) F(x)\n") ==
          std::vector<std::string>{"a", "f", "a", "b", "(", "c", ",", "d", ")", "e", "f"});
  }

  SECTION("stringizing uses unexpanded tokens and repeated substitutions share the prescan result") {
    CHECK(pp_tokens("#define TWICE(x) #x x x\n#define EMPTY\nTWICE(__COUNTER__) TWICE(EMPTY) __COUNTER__\n") ==
          std::vector<std::string>{"\"__COUNTER__\"", "0", "0", "\"EMPTY\"", "1"});
  }

  SECTION("malformed definitions and calls diagnose without aborting expansion") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    const auto list = preprocess_string(pp, "args.c",
                                        "#define D(a, a) a\n#define A ## x\n#define B x ##\n#define C(a) #b\n"
                                        "#define H(a, ...) #a #__VA_ARGS__\n#define O #b\n"
                                        "#define F(a) a\n#define G(a, b) a b\nF(1, 2) G(3) x\n");
    CHECK(token_texts(list) == std::vector<std::string>{"1", "3", "x"});
    CHECK(pp.is_defined("H"));
    CHECK(pp.is_defined("O"));
    const auto errors = diagnostics_of(ctx);
    REQUIRE(errors.size() == 6);
    CHECK(errors[0].message == to_string(PPUnaryError::DuplicateParameter, "a"));
    for (const auto &error : std::span(errors).subspan(1, 2))
      CHECK(error.message == to_string(PPNullaryError::PasteAtEdge));
    CHECK(errors[3].message == to_string(PPNullaryError::HashWithoutParameter));
    CHECK(errors[4].message == to_string(PPUnaryError::TooManyArguments, "F"));
    CHECK(errors[5].message == to_string(PPUnaryError::TooFewArguments, "G"));
  }

  SECTION("directives inside an invocation run once and pragmas precede the replacement") {
    CompileContext ctx(rv32_data_layout());
    ctx.vfs().add_file("/main.c",
                       "#define F(x) x x\n"
                       "#define ARG_HEADER(x) x\n"
                       "#define first changed\n"
                       "F(\n"
                       "#pragma first\n"
                       "#include ARG_HEADER(\"arg.h\")\n"
                       "#pragma last\n"
                       ")\n"
                       "tail\n");
    ctx.vfs().add_file("/arg.h", "#warning w\n__COUNTER__\n");
    Preprocessor pp(ctx);
    const auto list = preprocess_file(pp, "/main.c");
    REQUIRE(token_texts(list) ==
            std::vector<std::string>{"#", "pragma", "first", "#", "pragma", "last", "0", "0", "tail"});
    CHECK(list.front().at_bol());

    const auto &diagnostics = ctx.diagnostics();
    REQUIRE(diagnostics.count() == 1);
    const auto diagnostic = diagnostics.begin();
    CHECK(diagnostic->first.file == ctx.sources().find("/arg.h"));
    CHECK(diagnostic->second.severity == Severity::Warning);
    CHECK(diagnostic->second.message == "w");
  }

  SECTION("an unterminated invocation runs each directive in its arguments once") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    const auto list = preprocess_string(pp, "open.c",
                                        "#line 50\n#define F(a) a\nF(1\n#pragma first\n#warning w\n#pragma second\n");
    REQUIRE(token_texts(list) ==
            std::vector<std::string>{"F", "#", "pragma", "first", "#", "pragma", "second", "(", "1"});
    for (const auto &tok : std::span(list).last(2)) CHECK(ctx.locations().presumed_line(tok) == 51);
    // Diagnostics sort by source position even though the warning runs before the invocation fails.
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 2);
    CHECK(diagnostics[0].message == to_string(PPUnaryError::UnterminatedInvocation, "F"));
    CHECK(diagnostics[1].message == "w");
  }

  SECTION("an invocation ending at header EOF leaves the includer's closing parenthesis unread") {
    CompileContext ctx(rv32_data_layout());
    ctx.vfs().add_file("/main.c", "#define F(x) x x\n#include \"open.h\"\n) tail\n");
    ctx.vfs().add_file("/open.h", "F(1\n");
    Preprocessor pp(ctx);
    const auto list = preprocess_file(pp, "/main.c");
    REQUIRE(token_texts(list) == std::vector<std::string>{"F", "(", "1", ")", "tail"});
    CHECK(list[3].location.file == ctx.sources().find("/main.c"));

    const auto &diagnostics = ctx.diagnostics();
    REQUIRE(diagnostics.count() == 1);
    const auto diagnostic = diagnostics.begin();
    CHECK(diagnostic->first.file == ctx.sources().find("/open.h"));
    CHECK(diagnostic->second.severity == Severity::Error);
    CHECK(diagnostic->second.message == to_string(PPUnaryError::UnterminatedInvocation, "F"));
  }
}

TEST_CASE("C Preprocessor conditionals and #if constant expression evaluation",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  SECTION("conditional branches skip nested groups and leave later elif operands unexpanded") {
    const auto toks = pp_tokens(
        "#define A 1\n"
        "#ifdef B\n"
        "bad1\n"
        "#if 1\n"
        "#include \"missing.h\"\n"
        "#endif\n"
        "#elifdef A\n"
        "ok1\n"
        "#elif __COUNTER__\n"
        "#else\n"
        "bad2\n"
        "#endif\n"
        "#if defined(A) && !defined B\n"
        "ok2\n"
        "#endif\n"
        "__COUNTER__\n");
    CHECK(toks == std::vector<std::string>{"ok1", "ok2", "0"});
  }

  SECTION("EOF reports an unclosed conditional once per main file") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    const auto &diagnostics = ctx.diagnostics();
    const auto unterminated = to_string(PPNullaryError::UnterminatedConditional);

    REQUIRE(pp.open_string("first.c", "#if 0\nskipped\n"));
    CHECK(pp.next_token()->is_eof());
    CHECK(pp.next_token()->is_eof());
    REQUIRE(diagnostics.count() == 1);
    CHECK(diagnostics.begin()->first.file == ctx.sources().find("first.c"));
    CHECK(diagnostics.begin()->second.message == unterminated);

    REQUIRE(pp.open_string("second.c", "#elif 1\n#else\n#endif\nkept\n#if 0\nskipped\n"));
    CHECK(pp.next_token()->text == "kept");
    REQUIRE(diagnostics.count() == 4);
    auto diagnostic = diagnostics.begin();
    for (const auto error : {PPNullaryError::StrayElif, PPNullaryError::StrayElse, PPNullaryError::StrayEndif}) {
      ++diagnostic;
      CHECK(diagnostic->second.message == to_string(error));
    }

    CHECK(pp.next_token()->is_eof());
    CHECK(pp.next_token()->is_eof());
    REQUIRE(diagnostics.count() == 5);
    const auto reopened_file = ctx.sources().find("second.c");
    const auto eof_diagnostic = std::ranges::find_if(diagnostics, [&](const auto &entry) {
      return entry.first.file == reopened_file && entry.second.message == unterminated;
    });
    CHECK(eof_diagnostic != diagnostics.end());
  }

  SECTION("conditional arithmetic follows the target widths and short-circuits") {
    DataLayout layout = rv32_data_layout();
    layout.intmax_type = IntKind::Long;
    CompileOptions opts;
    opts.std = CStd::C23;
    CHECK(pp_tokens("#if 2 + 3 * 4 == 14 && 1 << 2 + 1 == 8 && -1 < 0 && -1U > 0 && true && UNKNOWN_SYM == 0\n"
                    "precedence\n#endif\n"
                    "#if 0x7fffffff + 1 < 0 && 0xffffffffu + 1 == 0 && -1 >> 40 == -1\nwrap\n#endif\n"
                    "#if '\\xff\\xff\\xff\\xff' < 0 && L'\\xffffffff' < 0 && '\\xff' > 0 && !(u'\\xffff' > -1)\n"
                    "characters\n#endif\n"
                    "#if 8 - 3 - 2 == 3 && (1 ? 0 : 1 ? 2 : 3) == 0\n"
                    "associativity\n#endif\n"
                    "#if (0 && (1 / 0)) || (1 || (1 / 0)) && (1 ? 1 : (1 / 0)) && (0 ? (1 / 0) : 1)\n"
                    "short_circuit\n#endif\n",
                    layout, opts) ==
          std::vector<std::string>{"precedence", "wrap", "characters", "associativity", "short_circuit"});
  }

  SECTION("#if errors locate a missing operand at the directive's end and note a token's macro expansion") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    (void)preprocess_string(pp, "missing.c",
                            "#define INCOMPLETE 1 +\n"
                            "#if 1 +\n"
                            "#endif\n"
                            "#if 0\n"
                            "#elif INCOMPLETE\n"
                            "#endif\n"
                            "#define QUOTIENT 1 / 0\n"
                            "#if QUOTIENT\n"
                            "#endif\n");
    const auto &diagnostics = ctx.diagnostics();
    REQUIRE(diagnostics.count() == 3);
    auto diagnostic = diagnostics.begin();
    const auto file = ctx.sources().find("missing.c");
    for (const auto end : {support::Location(1, 7), support::Location(4, 16)}) {
      CHECK(diagnostic->first.file == file);
      CHECK(diagnostic->first.span.lower() == end);
      CHECK(diagnostic->first.span.upper() == end);
      CHECK(diagnostic->second.message == to_string(PPNullaryError::ExpectedExpressionInIf));
      ++diagnostic;
    }
    CHECK(diagnostic->second.message == to_string(PPNullaryError::DivisionByZeroInIf));
    REQUIRE(diagnostic->second.notes.size() == 1);
    CHECK(diagnostic->second.notes.front().message == "in expansion of macro 'QUOTIENT'");
  }

  SECTION("invalid tokens are reported only if they survive preprocessing") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    auto list = preprocess_string(pp, "bad.c",
                                  "#if 0\n"
                                  "\"\\x\" @\n"
                                  "#endif\n"
                                  "#warning don't\n"
                                  "#error stop now\n"
                                  "'\\x' \x01\n");
    REQUIRE(ctx.diagnostics().count() == 2);
    auto directive = ctx.diagnostics().begin();
    CHECK(directive->first.span.lower() == support::Location(3, 0));
    CHECK(directive->second.severity == Severity::Warning);
    CHECK(directive->second.message == "don't");
    ++directive;
    CHECK(directive->first.span.lower() == support::Location(4, 0));
    CHECK(directive->second.severity == Severity::Error);
    CHECK(directive->second.message == "stop now");

    for (const auto &tok : list) report_if_invalid(tok, ctx);
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 4);
    CHECK(diagnostics[2].message == to_string(LexError::InvalidChar, "'\\x'"));
    CHECK(diagnostics[3].message == "stray '\\1' in program");
  }

  SECTION("defined produced by macro expansion is evaluated") {
    CHECK(pp_tokens("#define D defined(X)\n#define X\n#if D\nyes\n#endif\n") == std::vector<std::string>{"yes"});
    CHECK(pp_tokens("#define D defined\n#define ID(x) x\n#define X\n#if ID(D) X\nyes\n#endif\nID(D)\n") ==
          std::vector<std::string>{"yes", "defined"});
  }

  SECTION("nested prescan and conditional lookahead stop at their own EOFs") {
    CHECK(pp_tokens("#define F(x) 0\n#define NAME F\n#define ID(x) x\n#if 1 || ID(NAME)\n(kept)\n#endif\n") ==
          std::vector<std::string>{"(", "kept", ")"});
  }
}

TEST_CASE("C Preprocessor includes, pragmas, #line, and built-ins",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  SECTION("quoted, angled, computed #include, __has_include, and #pragma once") {
    CompileOptions opts;
    opts.include_dirs.push_back({"/sys"});
    CompileContext ctx(rv32_data_layout(), opts);
    ctx.vfs().add_file("/sys/once.h", "#pragma once\n#define FROM_ONCE 9\nint x;\n");
    ctx.vfs().add_file("/sys/probe.h", "#define PROBE __has_include\n");
    ctx.vfs().add_file("/proj/dir/x.h", "#define FROM_LOCAL 7\n");
    ctx.vfs().add_file("/proj/main.c",
                       "#include <probe.h>\n"
                       "#define HDR \"dir\\x.h\"\n"
                       "#define PICK(a, b) a\n"
                       "#define END >\n"
                       "#if __has_include(<once.h END) && PROBE(PICK(HDR, (1, 2)))"
                       " && __has_include(\"dir\\x.h\") && !__has_include(<missing.h>)\n"
                       "__INCLUDE_LEVEL__\n"
                       "#include <once.h>\n"
                       "#include <once.h>\n"
                       "#include HDR\n"
                       "FROM_ONCE FROM_LOCAL __INCLUDE_LEVEL__\n"
                       "#endif\n");

    Preprocessor pp(ctx);
    REQUIRE(pp.open_file("/proj/main.c"));
    REQUIRE(pp.next_token()->text == "0");
    CHECK_FALSE(pp.is_defined("FROM_ONCE"));
    CHECK_FALSE(ctx.sources().find("/sys/once.h"));

    const auto list = drain(pp);
    CHECK(token_texts(list) == std::vector<std::string>{"int", "x", ";", "9", "7", "0"});
    CHECK(preprocess_string(pp, "reopened.c", "#include <once.h>\n").empty());
    CHECK_FALSE(ctx.has_errors());
  }

  SECTION("#embed yields one token per non-empty resource that holds its bytes") {
    CompileOptions opts;
    opts.include_dirs.push_back({"/sys"});
    CompileContext ctx(rv32_data_layout(), opts);
    const std::string bytes("A\0\xff", 3);
    ctx.vfs().add_file("/sys/r.bin", bytes);
    ctx.vfs().add_file("/proj/empty.bin", "");
    ctx.vfs().add_file("/proj/main.c", "int a[] = {\n#embed <r.bin>\n};\n"
                                       "#define R \"/sys/r.bin\"\n#embed R\n#embed \"empty.bin\"\n"
                                       "#if 0\n#embed\n#embed 5 \"x\"\n#endif\n"
                                       "#embed <missing.bin>\n#embed\n");
    Preprocessor pp(ctx);
    const auto list = preprocess_file(pp, "/proj/main.c");

    std::vector<Token> embeds;
    for (const auto &tok : list)
      if (tok.is_category(CCategory::Embed)) embeds.push_back(tok);
    // The empty resource adds no token, and the second #embed of /sys/r.bin reuses the registered bytes.
    REQUIRE(embeds.size() == 2);
    CHECK(embeds[0].decoded_str == bytes);
    CHECK(embeds[0].text == "/sys/r.bin");
    CHECK(embeds[1].decoded_str.data() == embeds[0].decoded_str.data());
    PreprocessedWriter writer(ctx, false);
    for (const auto &tok : list) writer.add(tok);
    CHECK(writer.finish() == "int a[] = {\n65,0,255\n};\n65,0,255\n");
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 2);
    CHECK(diagnostics[0].message == to_string(PPUnaryError::ResourceNotFound, "missing.bin"));
    CHECK(diagnostics[1].message == to_string(PPNullaryError::ExpectedEmbedFilename));
  }

  SECTION("#embed limit truncates the resource and a bad parameter embeds nothing") {
    CompileContext ctx(rv32_data_layout());
    ctx.vfs().add_file("/proj/abc.bin", "ABCDEF");
    ctx.vfs().add_file("/proj/limit.c", "#define N 2\n#define R \"abc.bin\"\n"
                                        "#embed \"abc.bin\" limit(3)\n#embed \"abc.bin\" __limit__(N)\n"
                                        "#embed \"abc.bin\" limit(100)\n#embed \"abc.bin\" limit(0)\n"
                                        "#embed R limit(1)\n#embed \"abc.bin\" limit(1) limit(2)\n"
                                        "#embed \"abc.bin\" frobnicate\n#embed \"abc.bin\" gnu::frob(1)\n"
                                        "#embed \"abc.bin\" limit(defined N)\n#embed \"abc.bin\" limit(-1)\n"
                                        "#embed \"abc.bin\" limit[1]\n#embed \"abc.bin\" limit(1\n"
                                        "#embed \"abc.bin\" limit()\n");
    Preprocessor pp(ctx);
    std::vector<std::string_view> embedded;
    for (const auto &tok : preprocess_file(pp, "/proj/limit.c"))
      if (tok.is_category(CCategory::Embed)) embedded.push_back(tok.decoded_str);
    CHECK(embedded == std::vector<std::string_view>{"ABC", "AB", "ABCDEF", "A"});
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 8);
    CHECK(diagnostics[0].message == to_string(PPUnaryError::DuplicateEmbedParameter, "limit"));
    CHECK(diagnostics[1].message == to_string(PPUnaryError::UnknownEmbedParameter, "frobnicate"));
    CHECK(diagnostics[2].message == to_string(PPUnaryError::UnknownEmbedParameter, "gnu::frob"));
    CHECK(diagnostics[3].message == to_string(PPNullaryError::DefinedInEmbedParameter));
    CHECK(diagnostics[4].message == to_string(PPNullaryError::NegativeEmbedOperand));
    CHECK(diagnostics[5].message == to_string(PPUnaryError::ExpectedLParenAfter, "limit"));
    CHECK(diagnostics[6].message == to_string(PPUnaryError::ExpectedRParenAfterOperand, "limit"));
    // limit() reaches the #if evaluator, which reports the missing expression.
    CHECK(diagnostics[7].message == to_string(PPNullaryError::ExpectedExpressionInIf));
  }

  SECTION("#embed prefix and suffix wrap the bytes and if_empty replaces an empty resource") {
    CompileContext ctx(rv32_data_layout());
    ctx.vfs().add_file("/proj/abc.bin", "ABCDEF");
    ctx.vfs().add_file("/proj/empty.bin", "");
    ctx.vfs().add_file("/proj/wrap.c", "#define P 1, 2,\n"
                                       "#embed \"abc.bin\" limit(2) prefix(0, ) suffix(, 9)\n"
                                       "#embed \"empty.bin\" prefix(0, ) suffix(, 9) if_empty(42)\n"
                                       "#embed \"abc.bin\" if_empty(42) limit(0)\n"
                                       "#embed \"abc.bin\" __prefix__(P) limit(1)\n"
                                       "#embed \"abc.bin\" limit(1) prefix() suffix() if_empty()\n"
                                       "#embed \"empty.bin\" prefix(1) suffix(2)\n"
                                       "#embed \"abc.bin\" prefix\n#embed \"abc.bin\" prefix(1) prefix(2)\n"
                                       "#embed \"abc.bin\" __suffix__[1]\n");
    Preprocessor pp(ctx);
    const auto list = preprocess_file(pp, "/proj/wrap.c");
    PreprocessedWriter writer(ctx, false);
    for (const auto &tok : list) writer.add(tok);
    CHECK(writer.finish() == "0, 65,66 , 9\n42\n42\n1, 2, 65\n65\n");
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 3);
    CHECK(diagnostics[0].message == to_string(PPUnaryError::ExpectedLParenAfter, "prefix"));
    CHECK(diagnostics[1].message == to_string(PPUnaryError::DuplicateEmbedParameter, "prefix"));
    CHECK(diagnostics[2].message == to_string(PPUnaryError::ExpectedLParenAfter, "suffix"));
  }

  SECTION("__has_embed gives 0, 1 or 2, and an unknown parameter gives 0 without a diagnostic") {
    CompileContext ctx(rv32_data_layout());
    ctx.vfs().add_file("/proj/abc.bin", "ABCDEF");
    ctx.vfs().add_file("/proj/empty.bin", "");
    ctx.vfs().add_file("/proj/probe.c", "#define R \"abc.bin\"\n"
                                        "__has_embed(\"abc.bin\") __has_embed(\"empty.bin\")\n"
                                        "__has_embed(\"nope.bin\")\n"
                                        "__has_embed(\"abc.bin\" limit(0)) __has_embed(R limit(1))\n"
                                        "__has_embed(\"abc.bin\" gnu::frob) __has_embed(\"abc.bin\" frobnicate)\n"
                                        "#if 0\n__has_embed(<<<)\n#endif\n"
                                        "__has_embed(\"abc.bin\" limit(1) limit(2))\n"
                                        "#if __has_embed(\"abc.bin\") == __STDC_EMBED_FOUND__\nok\n#endif\n");
    Preprocessor pp(ctx);
    const auto list = preprocess_file(pp, "/proj/probe.c");
    CHECK(token_texts(list) == std::vector<std::string>{"1", "2", "0", "2", "1", "0", "0", "0", "ok"});
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics[0].message == to_string(PPUnaryError::DuplicateEmbedParameter, "limit"));
  }

  SECTION("an unterminated computed __has_include operand leaves the next line pending") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    const auto list =
        preprocess_string(pp, "open.c", "#define HDR \"missing.h\"\n#if !__has_include(HDR\nkept\n#endif\n");
    CHECK(token_texts(list) == std::vector<std::string>{"kept"});
    REQUIRE(ctx.diagnostics().count() == 1);
    const auto diagnostic = ctx.diagnostics().begin();
    CHECK(diagnostic->first.file == ctx.sources().find("open.c"));
    CHECK(diagnostic->first.span.lower() == support::Location(1, 5));
    CHECK(diagnostic->second.message == to_string(PPUnaryError::ExpectedRParenAfterOperand, "__has_include"));
  }

  SECTION("#include_next continues after the directory where the file was found") {
    // /inc is a string prefix of /inc2, but /inc2/w.h was not found in /inc.
    CompileOptions opts;
    opts.include_dirs = {{"/inc"}, {"/inc2"}, {"/inc3"}};
    CompileContext ctx(rv32_data_layout(), opts);
    ctx.vfs().add_file("/inc2/w.h",
                       "two\n#if defined(__has_include) && __has_include_next(<w.h>)\n#include_next <w.h>\n#endif\n"
                       "#include \"local.h\"\n#include_next <tail.h>\n");
    ctx.vfs().add_file("/inc2/local.h", "local\n#include_next \"local.h\"\n");
    ctx.vfs().add_file("/inc/local.h", "continued\n");
    ctx.vfs().add_file("/inc2/tail.h", "skipped\n");
    ctx.vfs().add_file("/inc3/w.h", "three\n");
    ctx.vfs().add_file("/inc3/tail.h", "tail\n");
    ctx.vfs().add_file("/main.c", "#include <w.h>\ndone\n");

    Preprocessor pp(ctx);
    auto list = preprocess_file(pp, "/main.c");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list) == std::vector<std::string>{"two", "three", "local", "continued", "tail", "done"});
  }

  SECTION("#line, invocation-site __LINE__/__FILE__, __COUNTER__, and __INCLUDE_LEVEL__") {
    CompileContext ctx(rv32_data_layout());
    ctx.vfs().add_file("/sub.h", "#line 200 \"virt.h\"\n__FILE__ __BASE_FILE__ __LINE__ __INCLUDE_LEVEL__\n");
    ctx.vfs().add_file("/top.c",
                       "#define HERE __LINE__\n"
                       "#define FILE __FILE__\n"
                       "#line 100 \"virt.c\"\n"
                       "HERE FILE __COUNTER__ __COUNTER__ __INCLUDE_LEVEL__\n"
                       "#include \"sub.h\"\n#include \"sub.h\"\n");

    Preprocessor pp(ctx);
    auto list = preprocess_file(pp, "/top.c");
    CHECK(!ctx.has_errors());
    REQUIRE(token_texts(list) ==
            std::vector<std::string>{"100", "\"virt.c\"", "0", "1", "0", "\"virt.h\"", "\"/top.c\"", "200", "1",
                                     "\"virt.h\"", "\"/top.c\"", "200", "1"});
    CHECK(list[0].expansion);
    CHECK(list[0].at_bol());
    CHECK(list[1].expansion);
    CHECK(list[1].has_space());
    CHECK(list[1].decoded_str == "virt.c");
  }

  SECTION("line control changes the reported location of a macro invocation") {
    CompileContext ctx(rv32_data_layout());
    ctx.vfs().add_file("/defs/probe.h",
                       "#define REPORT DETAILS\n#define DETAILS __FILE__ __LINE__ __has_include(\"local.h\")\n");
    ctx.vfs().add_file("/src/local.h", "");
    ctx.vfs().add_file("/src/main.c", "#include \"/defs/probe.h\"\n#line 120 \"virtual.c\"\nREPORT __LINE__\n");

    Preprocessor pp(ctx);
    const auto list = preprocess_file(pp, "/src/main.c");
    REQUIRE(token_texts(list) == std::vector<std::string>{"\"virtual.c\"", "120", "1", "120"});
    CHECK_FALSE(ctx.has_errors());

    const auto &locations = ctx.locations();
    REQUIRE(list[0].expansion);
    const auto invocation = locations.expansion_location(list[0]);
    CHECK(invocation.file == ctx.sources().find("/src/main.c"));
    CHECK(invocation.span.lower() == support::Location(2, 0));
    CHECK(locations.presumed_file(list[0]) == ctx.sources().find("virtual.c"));
    CHECK(locations.presumed_line(list[0]) == 120);
    CHECK_FALSE(list[3].expansion);
    CHECK(locations.expansion_location(list[3]) == list[3].location);

    PreprocessedWriter writer(ctx, true);
    for (const auto &tok : list) writer.add(tok);
    CHECK(writer.finish() == "# 120 \"virtual.c\"\n\"virtual.c\" 120 1 120\n");
  }

  SECTION("PreprocessedWriter separates tokens that would lex as one") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    auto list = preprocess_string(pp, "paste.c",
                                  "#pragma pack(1)\n"
                                  "#define P +\n"
                                  "#define E\n"
                                  "#define N 1e\n"
                                  "#define I(x) x\n"
                                  "#define HASH #\n"
                                  "P+ -E- a/E/b N+ I(.)5 I(x)1 I(L)\"s\" I(.). a+++b\n"
                                  "I(1e)+ /I(*) .I(1) I(foo)bar <I(:) :I(>)\n"
                                  "HASH define foo bar\n");
    REQUIRE(!ctx.has_errors());
    PreprocessedWriter writer(ctx, false);
    for (const auto &tok : list) writer.add(tok);
    const auto written = writer.finish();
    CHECK(written == "#pragma pack(1)\n"
                     "+ + - - a/ /b 1e + . 5 x 1 L \"s\" . . a+++b\n"
                     "1e + / * . 1 foo bar < : : >\n"
                     " # define foo bar\n");
    const auto relexed = lex_text(ctx, written, ctx.short_arena());
    REQUIRE(relexed.size() == list.size());
    for (std::size_t i = 0; i < list.size(); ++i) {
      CAPTURE(i);
      CHECK(relexed[i].category == list[i].category);
      CHECK(relexed[i].text == list[i].text);
    }
    CHECK(!ctx.has_errors());
  }

  SECTION("#line handles spliced operands and high physical line numbers") {
    CHECK(pp_tokens("#define NUM 010\n#define LINE NUM\n#define FILE \"virt.c\"\n"
                    "#line \\\nLINE FILE\n__LINE__ __FILE__\n") == std::vector<std::string>{"10", "\"virt.c\""});
    // Rows past 65535 saturate in Location.
    CHECK(pp_tokens(std::string(70000, '\n') + "#line 5\n__LINE__\n") == std::vector<std::string>{"5"});
  }

  SECTION("a malformed directive reports one error and leaves the next line pending") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    const auto list = preprocess_string(pp, "line.c",
                                        "#define BAD 2147483648\n# 20 \"mapped.c\" 1\n"
                                        "#line\n#line BAD\n__LINE__ __FILE__\n"
                                        "#\n#unknown\n#undef\n#define F(x) x\n#line 40 F(1\n__LINE__\n");
    CHECK(token_texts(list) == std::vector<std::string>{"22", "\"mapped.c\"", "40"});
    const auto &diagnostics = ctx.diagnostics();
    REQUIRE(diagnostics.count() == 5);
    auto diagnostic = diagnostics.begin();
    CHECK(diagnostic->second.message == to_string(PPNullaryError::InvalidLineNumber));
    CHECK(diagnostic->first.span.lower() == support::Location(0, 12));
    REQUIRE(diagnostic->second.notes.size() == 1);
    CHECK(diagnostic->second.notes.front().where.span.lower() == support::Location(3, 6));
    ++diagnostic;
    CHECK(diagnostic->second.message == to_string(PPNullaryError::ExpectedLineNumber));
    CHECK(diagnostic->first.span.lower() == support::Location(2, 0));
    CHECK((++diagnostic)->second.message == to_string(PPUnaryError::InvalidDirective, "unknown"));
    CHECK((++diagnostic)->second.message == to_string(PPNullaryError::ExpectedMacroNameAfterUndef));
    CHECK((++diagnostic)->second.message == to_string(PPUnaryError::UnterminatedInvocation, "F"));
  }

  SECTION("a generated pragma preserves its name and a following inline hash") {
    CHECK(pp_tokens("#define first changed\n_Pragma(\"first\") # define X 1\nfirst X\n") ==
          std::vector<std::string>{"#", "pragma", "first", "#", "define", "X", "1", "changed", "X"});
    CHECK(pp_tokens(R"src(_Pragma(L"\"a\\n\""))src") == std::vector<std::string>{"#", "pragma", R"("a\n")"});
    CHECK(pp_tokens("_Pragma(\"\")") == std::vector<std::string>{"#", "pragma"});
  }

  SECTION("malformed _Pragma operands replay tokens through EOF") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    const auto list = preprocess_string(pp, "pragma.c", "_Pragma(\"first\" # tail\n_Pragma(\"last\"");
    CHECK(token_texts(list) ==
          std::vector<std::string>{"_Pragma", "(", "\"first\"", "#", "tail", "_Pragma", "(", "\"last\""});
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 2);
    for (const auto &diagnostic : diagnostics) CHECK(diagnostic.message == to_string(PPNullaryError::PragmaOperand));
  }

  SECTION("a built-in and malformed pragma leave the enclosing macro disabled") {
    CompileContext ctx(rv32_data_layout());
    Preprocessor pp(ctx);
    const auto list = preprocess_string(pp, "pragma.c", "#define F __COUNTER__ _Pragma(F)\nF F\n");
    CHECK(token_texts(list) == std::vector<std::string>{"0", "_Pragma", "(", "F", ")", "1", "_Pragma", "(", "F", ")"});
    REQUIRE(ctx.diagnostics().count() == 2);
    for (const auto &diagnostic : diagnostics_of(ctx))
      CHECK(diagnostic.message == to_string(PPNullaryError::PragmaOperand));
  }
}

TEST_CASE("C Preprocessor open reports why a source cannot be read",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("once.c", "first second third"));
  REQUIRE(pp.next_token()->text == "first");

  const auto missing = pp.open_file("/missing.c");
  REQUIRE(!missing);
  CHECK(missing.error().matches(PPUnaryError::CannotOpenSource, "/missing.c"));
  REQUIRE(pp.next_token()->text == "second");

  const auto again = pp.open_string("once.c", "replacement");
  REQUIRE(!again);
  CHECK(again.error().matches(PPUnaryError::SourceAlreadyRead, "once.c"));
  CHECK(token_texts(drain(pp)) == std::vector<std::string>{"third"});

  REQUIRE(pp.open_file("once.c"));
  const auto list = drain(pp);
  REQUIRE(token_texts(list) == std::vector<std::string>{"first", "second", "third"});
  CHECK(list.front().location.file == ctx.sources().find("once.c"));
  CHECK(preprocess_string(pp, "empty.c", "").empty());
  ctx.vfs().add_file("/empty.c", "");
  CHECK(preprocess_file(pp, "/empty.c").empty());
  CHECK_FALSE(ctx.has_errors());
}

TEST_CASE("C Preprocessor can reopen during an included macro expansion",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  ctx.vfs().add_file("/main.c", "#include \"sub.h\"\nold\n");
  ctx.vfs().add_file("/sub.h", "#define LEAF first second\n#define PAIR LEAF third\n__BASE_FILE__ PAIR\n");
  Preprocessor pp(ctx);
  REQUIRE(pp.open_file("/main.c"));
  REQUIRE(pp.next_token()->text == "\"/main.c\"");
  REQUIRE(pp.next_token()->text == "first");

  const auto list = preprocess_string(pp, "new.c", "PAIR __INCLUDE_LEVEL__ __BASE_FILE__\n");
  CHECK(token_texts(list) == std::vector<std::string>{"first", "second", "third", "0", "\"new.c\""});
  CHECK_FALSE(ctx.has_errors());
}

TEST_CASE("C Preprocessor macro definitions survive releasing the short arena",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  Preprocessor pp(ctx);
  pp.define("S", "\"x\"");
  // End on an expansion to check that reaching EOF re-enables the macro.
  preprocess_string(pp, "defs.c",
                    "#define ADD(a, b) ((a) + (b))\n#define FOUR ADD(2, 2)\n#define T \"t\"\n"
                    "#undef __STDC_HOSTED__\nFOUR\n");

  // The arena reuses its first chunk unchanged, so overwrite it to expose any dangling token.
  ctx.reset_short();
  for (int i = 0; i < 16; ++i) std::memset(ctx.short_arena().allocate(512, 8), 0xAA, 512);

  const auto list = preprocess_string(pp, "use.c", "__SIZEOF_POINTER__ __STDC_HOSTED__ FOUR S T\n");
  CHECK(!ctx.has_errors());
  CHECK(token_texts(list) == std::vector<std::string>{"4", "__STDC_HOSTED__", "(", "(", "2", ")", "+", "(", "2", ")",
                                                      ")", "\"x\"", "\"t\""});
  std::vector<std::string> decoded;
  for (const auto &tok : list)
    if (tok.category == lex::TokenCategory::String) decoded.emplace_back(tok.decoded_str);
  CHECK(decoded == std::vector<std::string>{"x", "t"});
}

TEST_CASE("C Preprocessor yields include and once as identifiers", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  Preprocessor pp(ctx);
  const auto list = preprocess_string(pp, "main.c", "int include, once;\n");

  REQUIRE(list.size() == 5);
  CHECK(list[1].is_ident(PPIdent::Include));
  CHECK(list[3].is_ident(PPIdent::Once));
  CHECK_FALSE(ctx.has_errors());
}

TEST_CASE("C Preprocessor feeds TokenBuffer and writes optional line markers",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("fmt.c", "#define SQ(x) ((x) * (x))\n#define DECL int a = SQ(3);\n"
                                  "DECL\n#line 40 \"virt.c\"\nDECL\n#include \"missing.h\"\n"));
  lex::TokenBuffer<Token, Preprocessor> cursor(pp);
  PreprocessedWriter plain(ctx, false), marked(ctx, true);
  for (auto tok = cursor.advance(); !tok.is_eof(); tok = cursor.advance()) {
    plain.add(tok);
    marked.add(tok);
  }
  CHECK(plain.finish() == "int a = ((3) * (3));\nint a = ((3) * (3));\n");
  CHECK(marked.finish() == "# 3 \"fmt.c\"\nint a = ((3) * (3));\n# 40 \"virt.c\"\nint a = ((3) * (3));\n");
  REQUIRE(ctx.diagnostics().count() == 1);
  CHECK(ctx.diagnostics().begin()->second.message == to_string(PPUnaryError::HeaderNotFound, "missing.h"));
}

TEST_CASE("C Preprocessor frees the tokens of each finished declaration",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  constexpr int count = 500;
  std::string header = "#define DECLS int a[] = {1, 2, 3, 4}; int b;\n";
  for (int i = 0; i < count; ++i) header += "DECLS\n";
  CompileContext ctx(rv32_data_layout());
  Preprocessor pp(ctx);
  ctx.vfs().add_file("/a.h", header);
  ctx.vfs().add_file("/main.c", "#include \"a.h\"\nint b;\n");
  REQUIRE(pp.open_file("/main.c"));

  using Tokens = lex::TokenBuffer<Token, Preprocessor>;
  Tokens tokens(pp);
  int matching = 0;
  while (!tokens.peek().is_eof()) {
    Tokens::Checkpoint checkpoint(tokens);
    std::string text;
    do text += tokens.advance().text;
    while (!text.ends_with(';'));
    // The second declaration of an expansion is read after a release that must free nothing.
    if (text == "inta[]={1,2,3,4};" || text == "intb;") ++matching;
  }
  CHECK(matching == 2 * count + 1);
  CHECK(ctx.short_arena().capacity() == pepp::bts::ObjectArena::DEFAULT_CHUNK_SIZE);
}

TEST_CASE("C Preprocessor __has_attribute and __has_builtin leave the next token pending",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CHECK(pp_tokens("__has_attribute x\n__has_builtin(nested(x)) tail\n") ==
        std::vector<std::string>{"0", "x", "0", "tail"});
}

TEST_CASE("C Preprocessor records nested expansions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  Preprocessor pp(ctx);
  const auto list = preprocess_string(pp, "main.c", "#define A B\n#define B x\nA\n");
  REQUIRE(list.size() == 1);
  const auto &locations = ctx.locations();
  REQUIRE(list[0].expansion);
  const auto &inner = std::get<MacroExpansion>(locations.expansion(list[0].expansion));
  REQUIRE(inner.parent);
  const auto &outer = std::get<MacroExpansion>(locations.expansion(inner.parent));
  CHECK(!outer.parent);
  CHECK(ctx.idents().text(inner.macro_name) == "B");
  CHECK(ctx.idents().text(outer.macro_name) == "A");
  CHECK(outer.invocation_site.file == ctx.sources().find_or_add("main.c"));
  CHECK(outer.invocation_site.physical_line() == 3);
}

TEST_CASE("C Preprocessor places arguments under their own expansion entries",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  Preprocessor pp(ctx);
  const auto list = preprocess_string(pp, "main.c", "#define F(a) (a)\n#define G x\nF(x) F(G)\n");
  REQUIRE(list.size() == 6);
  const auto &locations = ctx.locations();
  const auto macro = list[0].expansion;
  REQUIRE(macro);
  CHECK(std::holds_alternative<MacroExpansion>(locations.expansion(macro)));
  CHECK(list[2].expansion == macro);

  const auto argument = list[1].expansion;
  REQUIRE(argument);
  const auto &entry = std::get<ArgumentExpansion>(locations.expansion(argument));
  CHECK(entry.parent == macro);
  CHECK(!entry.prior_expansion);
  CHECK(ctx.idents().text(entry.parameter) == "a");
  CHECK(locations.root_expansion(argument) == macro);
  for (std::size_t i = 0; i < 3; ++i) CHECK(locations.presumed_line(list[i]) == 3);

  REQUIRE(list[4].expansion);
  const auto &expanded = std::get<ArgumentExpansion>(locations.expansion(list[4].expansion));
  REQUIRE(list[3].expansion);
  const auto &outer = std::get<MacroExpansion>(locations.expansion(list[3].expansion));
  CHECK(ctx.idents().text(outer.macro_name) == "F");
  CHECK(expanded.parent == list[3].expansion);
  CHECK(expanded.parameter_site == entry.parameter_site);
  CHECK(expanded.parameter_site.span.lower() == support::Location(0, 14));
  CHECK(list[5].expansion == list[3].expansion);
  REQUIRE(expanded.prior_expansion);
  CHECK(ctx.idents().text(std::get<MacroExpansion>(locations.expansion(expanded.prior_expansion)).macro_name) == "G");
}

TEST_CASE("C Preprocessor tracks prior argument expansions",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  Preprocessor pp(ctx);
  const auto list = preprocess_string(pp, "main.c", "#define G 1 2\n#define F(x) x\nF(G) F(F(1))\n");
  REQUIRE(token_texts(list) == std::vector<std::string>{"1", "2", "1"});
  const auto &locations = ctx.locations();
  REQUIRE(list[0].expansion);
  CHECK(std::holds_alternative<ArgumentExpansion>(locations.expansion(list[0].expansion)));
  CHECK(list[0].expansion == list[1].expansion);

  REQUIRE(list[2].expansion);
  const auto &outer = std::get<ArgumentExpansion>(locations.expansion(list[2].expansion));
  REQUIRE(outer.prior_expansion);
  const auto &inner = std::get<ArgumentExpansion>(locations.expansion(outer.prior_expansion));
  CHECK_FALSE(inner.prior_expansion);
  CHECK(inner.parent != outer.parent);
  for (const auto parent : {inner.parent, outer.parent}) {
    REQUIRE(parent);
    CHECK(ctx.idents().text(std::get<MacroExpansion>(locations.expansion(parent)).macro_name) == "F");
  }
}

TEST_CASE("C Preprocessor places new tokens under the macro's entry",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  Preprocessor pp(ctx);
  const auto list = preprocess_string(pp, "main.c", "#define S(a) #a\n#define C(a) a ## 1\nS(x) C(x)\n");
  REQUIRE(list.size() == 2);
  CHECK(list[0].decoded_str == "x");
  CHECK(list[0].location.span.lower() == support::Location(0, 13));
  CHECK(list[1].location.span.lower() == support::Location(2, 7));
  CHECK(list[1].location.span.upper() == support::Location(2, 8));
  for (const auto &tok : list) {
    REQUIRE(tok.expansion);
    CHECK(std::holds_alternative<MacroExpansion>(ctx.locations().expansion(tok.expansion)));
  }
}

TEST_CASE("C Preprocessor reports each expansion note once in argument-chain order",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  Preprocessor pp(ctx);
  preprocess_string(pp, "main.c", "#define P(a, b) a ## b\n#define Q(x) P(x, -)\nQ(+)\n");
  REQUIRE(ctx.diagnostics().count(Severity::Error) == 1);
  const auto &notes = ctx.diagnostics().begin()->second.notes;
  REQUIRE(notes.size() == 4);
  CHECK(notes[0].message == "in argument 'a' of macro 'P'");
  CHECK(notes[1].message == "in argument 'x' of macro 'Q'");
  CHECK(notes[2].message == "in expansion of macro 'Q'");
  CHECK(notes[3].message == "in expansion of macro 'P'");
}
