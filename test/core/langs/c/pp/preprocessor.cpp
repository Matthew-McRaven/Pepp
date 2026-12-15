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
#include "core/langs/c/pp/directive_processor.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/pp/output.hpp"
#include "core/langs/c/pp/pragma.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/c/pp/source_stack.hpp"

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

std::string format(const std::vector<Token> &tokens, const CompileContext &ctx, bool line_markers = false) {
  PreprocessedWriter writer(ctx, line_markers);
  for (const auto &tok : tokens) writer.add(tok);
  return writer.finish();
}

std::vector<std::string> pp_tokens(std::string_view src, DataLayout layout = rv32(),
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
    const auto toks = pp_tokens("__pep10__ __BYTE_ORDER__ __SIZEOF_INT__ __SIZEOF_POINTER__ __STDC_NO_ATOMICS__",
                                pep10());
    CHECK(toks == std::vector<std::string>{"1", "4321", "2", "2", "1"});
  }

  SECTION("RV32 ILP32 little-endian target with atomics") {
    CompileContext ctx(rv32());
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
    DataLayout layout = rv32();
    layout.byte_order = std::endian::big;
    layout.int_t = {2, 2};
    CompileContext ctx(layout);
    Preprocessor pp(ctx);
    CHECK(pp.is_defined("__riscv"));
    CHECK(!pp.is_defined("__pep10__"));
  }

  SECTION("C standard version and CLI -D definitions") {
    CompileOptions opts;
    opts.std = CStd::C23;
    CompileContext ctx(rv32(), opts);
    Preprocessor pp(ctx);
    pp.define_cli("FLAG");
    pp.define_cli("EMPTY=");
    pp.define_cli("caf\\u00e9=42==42");
    pp.define_cli("na\u00efve");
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

TEST_CASE("C macro arguments borrow the invocation's unexpanded tokens",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CompileContext ctx(rv32());
  const auto tokens = lex_text(ctx, "F((x, y),, __COUNTER__, z)", ctx.short_arena());
  REQUIRE(tokens.size() == 13);
  const auto run = std::span<const Token>(tokens).subspan(2, tokens.size() - 3);
  const IdentID params[] = {ctx.idents().intern("a"), ctx.idents().intern("b")};
  Macro macro{.function_like = true, .params = params};

  SECTION("a nested argument, an empty argument, and an unsplit variadic tail") {
    macro.va_args_id = id_of(ReservedIdent::VaArgs);
    const auto args = bind_macro_args(ctx, macro, tokens.front(), run);
    REQUIRE(args.size() == 3);
    CHECK(args[0].ident_id == params[0]);
    CHECK(args[0].tokens.data() == run.data());
    CHECK(args[0].tokens.size() == 5);
    CHECK(args[1].ident_id == params[1]);
    CHECK(args[1].tokens.empty());
    CHECK(args[2].ident_id == macro.va_args_id);
    CHECK(args[2].is_va_args);
    CHECK(args[2].tokens.data() == run.subspan(7).data());
    CHECK(args[2].tokens.size() == 3);
    for (const auto &arg : args) CHECK_FALSE(arg.expanded);
    CHECK_FALSE(ctx.has_errors());
  }

  SECTION("count errors preserve the available fixed arguments") {
    const auto [count, error] = GENERATE(Catch::Generators::table<std::size_t, PPUnaryError>(
        {{5, PPUnaryError::TooFewArguments}, {10, PPUnaryError::TooManyArguments}}));
    CAPTURE(count);
    const auto args = bind_macro_args(ctx, macro, tokens.front(), run.first(count));
    REQUIRE(args.size() == 2);
    CHECK(args[0].tokens.size() == 5);
    CHECK(args[1].tokens.empty());
    REQUIRE(ctx.error_count() == 1);
    CHECK(ctx.diagnostics().begin()->second.message == to_string(error, "F"));
  }
}

TEST_CASE("C Preprocessor macro expansion, stringize, paste, and variadics",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  SECTION("object-like vs function-like whitespace rule and #undef") {
    const auto toks = pp_tokens(
        "#define OBJ (x)\n"
        "#define FN(x) (x + 1)\n"
        "OBJ FN(3)\n"
        "#undef OBJ\n"
        "OBJ\n");
    CHECK(toks == std::vector<std::string>{"(", "x", ")", "(", "3", "+", "1", ")", "OBJ"});
  }

  SECTION("self-referential and mutually recursive macros stop while the macro is locked") {
    const auto toks = pp_tokens(
        "#define A A + 1\n"
        "#define B C\n"
        "#define C B\n"
        "A B\n");
    CHECK(toks == std::vector<std::string>{"A", "+", "1", "B"});
  }

  SECTION("a universal character name and its UTF-8 form define and expand the same macro") {
    const auto toks = pp_tokens(
        "#define caf\\u00e9 1\n"
        "#define na\u00efve 2\n"
        "caf\u00e9 na\\u00efve\n");
    CHECK(toks == std::vector<std::string>{"1", "2"});
  }

  SECTION("argument prescan, # stringizing, and chained ## pasting") {
    const auto toks = pp_tokens(
        "#define STR(x) #x\n"
        "#define XSTR(x) STR(x)\n"
        "#define NUM 99\n"
        "#define CAT3(a, b, c) a ## b ## c\n"
        "STR(NUM) XSTR(NUM) STR((1, 2)) CAT3(foo, _, bar) CAT3(,foo,) CAT3(foo,,bar)\n");
    CHECK(toks == std::vector<std::string>{"\"NUM\"", "\"99\"", "\"(1, 2)\"", "foo_bar", "foo", "foobar"});
  }

  SECTION("variadic __VA_ARGS__, C23 __VA_OPT__, and GNU comma elision") {
    const auto toks = pp_tokens(
        "#define LOG(fmt, ...) f(fmt __VA_OPT__(,) __VA_ARGS__)\n"
        "#define GLOG(fmt, args...) g(fmt, ## args)\n"
        "LOG(\"a\") LOG(\"b\", 1, 2)\n"
        "GLOG(\"c\") GLOG(\"d\", 3)\n");
    CHECK(toks == std::vector<std::string>{"f", "(", "\"a\"", ")", "f", "(", "\"b\"", ",", "1", ",", "2", ")",
                                           "g", "(", "\"c\"", ")", "g", "(", "\"d\"", ",", "3", ")"});
  }

  SECTION("a # produced by macro expansion does not start a directive") {
    constexpr std::string_view sources[] = {"#define H #\nH define X 1\nX\n", "#define E\nE # define X 1\nX\n"};
    for (const auto source : sources) {
      CAPTURE(source);
      CHECK(pp_tokens(source) == std::vector<std::string>{"#", "define", "X", "1", "X"});
    }
  }

  SECTION("## pastes a stringized operand") {
    CHECK(pp_tokens("#define W(a) L ## #a\nW(x)\n") == std::vector<std::string>{"L\"x\""});
  }

  SECTION("__VA_OPT__ tests the expanded variable arguments") {
    CHECK(pp_tokens("#define E\n#define F(...) a __VA_OPT__(b(c, d) e) f\nF(E) F(x)\n") ==
          std::vector<std::string>{"a", "f", "a", "b", "(", "c", ",", "d", ")", "e", "f"});
  }

  SECTION("stringizing escapes only inside string and character literals") {
    CHECK(pp_tokens("#define S(x) #x\nS(a \\ \"b\\n\")\n") == std::vector<std::string>{"\"a \\ \\\"b\\\\n\\\"\""});
  }

  SECTION("stringizing keeps the raw argument while repeated substitutions share its expansion") {
    CHECK(pp_tokens("#define TWICE(x) #x x x\n#define EMPTY\nTWICE(__COUNTER__) TWICE(EMPTY) __COUNTER__\n") ==
          std::vector<std::string>{"\"__COUNTER__\"", "0", "0", "\"EMPTY\"", "1"});
  }

  SECTION("malformed definitions are errors") {
    const auto has_errors = [](std::string_view src) {
      CompileContext ctx(rv32());
      Preprocessor pp(ctx);
      (void)preprocess_string(pp, "err.c", std::string(src));
      return ctx.has_errors();
    };
    CHECK(has_errors("#define F(a, a) a\n"));
    CHECK(has_errors("#define G ## x\n"));
    CHECK(has_errors("#define G x ##\n"));
    CHECK(has_errors("#define H(a) #b\n"));
    CHECK(!has_errors("#define H(a, ...) #a #__VA_ARGS__\n#define O #b\n"));
  }

  SECTION("argument count errors preserve the available fixed arguments") {
    CompileContext ctx(rv32());
    Preprocessor pp(ctx);
    const auto list = preprocess_string(pp, "args.c", "#define F(a) a\n#define G(a, b) a b\nF(1, 2) G(3) x\n");
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 2);
    CHECK(diagnostics[0].message == to_string(PPUnaryError::TooManyArguments, "F"));
    CHECK(diagnostics[1].message == to_string(PPUnaryError::TooFewArguments, "G"));
    CHECK(token_texts(list) == std::vector<std::string>{"1", "3", "x"});
  }

  SECTION("directives inside an invocation run once and pragmas precede the replacement") {
    CompileContext ctx(rv32());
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
    CompileContext ctx(rv32());
    Preprocessor pp(ctx);
    const auto list = preprocess_string(pp, "open.c",
                                        "#define F(a) a\nF(1\n#pragma first\n#warning w\n#pragma second\n");
    CHECK(token_texts(list) ==
          std::vector<std::string>{"F", "#", "pragma", "first", "#", "pragma", "second", "(", "1"});
    // Diagnostics sort by source position even though the warning runs before the invocation fails.
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 2);
    CHECK(diagnostics[0].message == to_string(PPUnaryError::UnterminatedInvocation, "F"));
    CHECK(diagnostics[1].message == "w");
  }

  SECTION("an invocation ending at header EOF leaves the includer's closing parenthesis unread") {
    CompileContext ctx(rv32());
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
    CompileContext ctx(rv32());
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

  SECTION("arithmetic precedence, signed vs unsigned, C23 true, and unknown identifiers") {
    CompileOptions opts;
    opts.std = CStd::C23;
    const auto toks = pp_tokens(
        "#if 2 + 3 * 4 == 14 && (-1 < 0) && (-1U > 0) && true && (UNKNOWN_SYM == 0)\n"
        "pass\n"
        "#else\n"
        "fail\n"
        "#endif\n",
        rv32(), opts);
    CHECK(toks == std::vector<std::string>{"pass"});
  }

  SECTION("arithmetic wraps at the width of intmax_t") {
    DataLayout layout = rv32();
    layout.intmax_type = IntKind::Long;
    layout.uintmax_type = IntKind::ULong;
    CHECK(pp_tokens("#if 0x7fffffff + 1 < 0 && 0xffffffffu + 1 == 0 && -1 >> 40 == -1\nok\n#endif\n", layout) ==
          std::vector<std::string>{"ok"});
  }

  SECTION("character constants take the signedness of their type") {
    // RV32 has unsigned char, but a plain constant is an int. u'' is unsigned, so -1 converts to its maximum.
    const auto toks = pp_tokens(
        "#if '\\xff\\xff\\xff\\xff' < 0 && L'\\xffffffff' < 0 && '\\xff' > 0 && !(u'\\xffff' > -1)\n"
        "ok\n"
        "#endif\n");
    CHECK(toks == std::vector<std::string>{"ok"});
  }

  SECTION("short-circuit logical and ternary operators skip division by zero") {
    const auto toks = pp_tokens(
        "#if (0 && (1 / 0)) || (1 || (1 / 0)) && (1 ? 1 : (1 / 0)) && (0 ? (1 / 0) : 1)\n"
        "ok\n"
        "#endif\n");
    CHECK(toks == std::vector<std::string>{"ok"});
  }

  SECTION("missing operands point to the end of the directive") {
    CompileContext ctx(rv32());
    Preprocessor pp(ctx);
    (void)preprocess_string(pp, "missing.c",
                            "#define INCOMPLETE 1 +\n"
                            "#if 1 +\n"
                            "#endif\n"
                            "#if 0\n"
                            "#elif INCOMPLETE\n"
                            "#endif\n");
    const auto &diagnostics = ctx.diagnostics();
    REQUIRE(diagnostics.count() == 2);
    auto diagnostic = diagnostics.begin();
    const auto file = ctx.sources().find("missing.c");
    for (const auto end : {support::Location(1, 7), support::Location(4, 16)}) {
      CHECK(diagnostic->first.file == file);
      CHECK(diagnostic->first.span.lower() == end);
      CHECK(diagnostic->first.span.upper() == end);
      CHECK(diagnostic->second.message == "expected expression in #if");
      ++diagnostic;
    }
  }

  SECTION("#warning, #error, and a missing #undef operand report at the directive") {
    CompileContext ctx(rv32());
    Preprocessor pp(ctx);
    (void)preprocess_string(pp, "diag.c",
                            "#warning check this\n"
                            "#error stop now\n"
                            "  #undef\n");
    const auto &diagnostics = ctx.diagnostics();
    REQUIRE(diagnostics.count() == 3);
    auto diagnostic = diagnostics.begin();
    CHECK(diagnostic->first.span.lower() == support::Location(0, 0));
    CHECK(diagnostic->second.severity == Severity::Warning);
    CHECK(diagnostic->second.message == "check this");
    ++diagnostic;
    CHECK(diagnostic->first.span.lower() == support::Location(1, 0));
    CHECK(diagnostic->second.severity == Severity::Error);
    CHECK(diagnostic->second.message == "stop now");
    ++diagnostic;
    CHECK(diagnostic->first.file == ctx.sources().find("diag.c"));
    CHECK(diagnostic->first.span.lower() == support::Location(2, 2));
    CHECK(diagnostic->second.message == to_string(PPNullaryError::ExpectedMacroNameAfterUndef));
  }

  SECTION("invalid tokens are reported only if they survive preprocessing") {
    CompileContext ctx(rv32());
    Preprocessor pp(ctx);
    auto list = preprocess_string(pp, "bad.c",
                                  "#if 0\n"
                                  "\"\\x\" @\n"
                                  "#endif\n"
                                  "#warning don't\n"
                                  "'\\x' @\n");
    const auto directives = diagnostics_of(ctx);
    REQUIRE(directives.size() == 1);
    CHECK(directives[0].message == "don't");

    for (const auto &tok : list) report_if_invalid(tok, ctx);
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 3);
    CHECK(diagnostics[1].message == to_string(LexError::InvalidChar));
    CHECK(diagnostics[2].message == to_string(PPUnaryError::StrayCharacter, "@"));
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
    CompileContext ctx(rv32(), opts);
    ctx.vfs().add_file("/sys/once.h", "#pragma once\n#define FROM_ONCE 9\nint x;\n");
    ctx.vfs().add_file("/sys/probe.h", "#define PROBE __has_include\n");
    ctx.vfs().add_file("/proj/local.h", "#define FROM_LOCAL 7\n");
    ctx.vfs().add_file("/proj/main.c",
                       "#include <probe.h>\n"
                       "#define HDR \"local.h\"\n"
                       "#define PICK(a, b) a\n"
                       "#define END >\n"
                       "#if __has_include(<once.h END) && PROBE(PICK(HDR, (1, 2)))"
                       " && !__has_include(<missing.h>)\n"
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

  SECTION("an unterminated computed __has_include operand leaves the next line pending") {
    CompileContext ctx(rv32());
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

  SECTION("quoted includes search the includer's directory, then quote-only and shared directories in order") {
    CompileOptions opts;
    opts.include_dirs = {{"/quote", true}, {"/sys"}};
    CompileContext ctx(rv32(), opts);
    ctx.vfs().add_file("/proj/local.h", "local\n");
    ctx.vfs().add_file("/quote/both.h", "quote\n");
    ctx.vfs().add_file("/sys/both.h", "sys\n");
    ctx.vfs().add_file("/quote/only.h", "only\n");
    ctx.vfs().add_file("/proj/main.c",
                       "#include_next \"local.h\"\n"
                       "#include \"both.h\"\n"
                       "#include <both.h>\n"
                       "#if !__has_include(<only.h>)\n"
                       "no\n"
                       "#endif\n");

    Preprocessor pp(ctx);
    auto list = preprocess_file(pp, "/proj/main.c");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list) == std::vector<std::string>{"local", "quote", "sys", "no"});
  }

  SECTION("#include_next skips the directory that supplied the current file") {
    CompileOptions opts;
    opts.include_dirs = {{"/sys1"}, {"/sys2"}};
    CompileContext ctx(rv32(), opts);
    ctx.vfs().add_file("/sys1/wrap.h", "int first;\n#include_next <wrap.h>\n");
    ctx.vfs().add_file("/sys2/wrap.h", "int second;\n");
    ctx.vfs().add_file("/main.c", "#include <wrap.h>\n");

    Preprocessor pp(ctx);
    auto list = preprocess_file(pp, "/main.c");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list) == std::vector<std::string>{"int", "first", ";", "int", "second", ";"});
  }

  SECTION("#include_next continues after the directory where the file was found") {
    // /inc is a string prefix of /inc2, but /inc2/w.h was not found in /inc.
    CompileOptions opts;
    opts.include_dirs = {{"/inc"}, {"/inc2"}, {"/inc3"}};
    CompileContext ctx(rv32(), opts);
    ctx.vfs().add_file("/inc2/w.h", "two\n#include_next <w.h>\n#include \"local.h\"\n#include_next <tail.h>\n");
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

  SECTION("#line, call-site __LINE__/__FILE__, __COUNTER__, and __INCLUDE_LEVEL__") {
    CompileContext ctx(rv32());
    ctx.vfs().add_file("/sub.h", "#line 200 \"virt.h\"\n__FILE__ __BASE_FILE__ __LINE__ __INCLUDE_LEVEL__\n");
    ctx.vfs().add_file("/top.c",
                       "#define HERE __LINE__\n"
                       "#define FILE __FILE__\n"
                       "#line 100 \"virt.c\"\n"
                       "HERE FILE __COUNTER__ __COUNTER__ __INCLUDE_LEVEL__\n"
                       "#include \"sub.h\"\n");

    Preprocessor pp(ctx);
    auto list = preprocess_file(pp, "/top.c");
    CHECK(!ctx.has_errors());
    REQUIRE(token_texts(list) ==
            std::vector<std::string>{"100", "\"virt.c\"", "0", "1", "0", "\"virt.h\"", "\"/top.c\"", "200", "1"});
    CHECK(list[0].expansion);
    CHECK(list[0].at_bol());
    CHECK(list[1].expansion);
    CHECK(list[1].has_space());
    CHECK(list[1].decoded_str == "virt.c");
  }

  SECTION("PreprocessedWriter emits plain text and optional #line markers") {
    CompileContext ctx(rv32());
    Preprocessor pp(ctx);
    auto list = preprocess_string(pp, "fmt.c",
                                  "#define VAL 5\n"
                                  "#define DECL int a = VAL;\n"
                                  "DECL\n"
                                  "#line 40 \"virt.c\"\n"
                                  "DECL\n");
    CHECK(!ctx.has_errors());
    CHECK(format(list, ctx) == "int a = 5;\nint a = 5;\n");
    CHECK(format(list, ctx, true) == "# 3 \"fmt.c\"\nint a = 5;\n# 40 \"virt.c\"\nint a = 5;\n");
  }

  SECTION("PreprocessedWriter separates tokens that would lex as one") {
    CompileContext ctx(rv32());
    Preprocessor pp(ctx);
    auto list = preprocess_string(pp, "paste.c",
                                  "#define P +\n"
                                  "#define E\n"
                                  "#define N 1e\n"
                                  "#define I(x) x\n"
                                  "P+ -E- a/E/b N+ I(.)5 I(x)1 I(L)\"s\" I(.). a+++b\n"
                                  "I(1e)+ /I(*) .I(1) I(foo)bar <I(:) :I(>)\n");
    REQUIRE(!ctx.has_errors());
    const auto written = format(list, ctx);
    CHECK(written == "+ + - - a/ /b 1e + . 5 x 1 L \"s\" . . a+++b\n"
                     "1e + / * . 1 foo bar < : : >\n");
    const auto relexed = lex_text(ctx, written, ctx.short_arena());
    REQUIRE(relexed.size() == list.size());
    for (std::size_t i = 0; i < list.size(); ++i) {
      CAPTURE(i);
      CHECK(relexed[i].category == list[i].category);
      CHECK(relexed[i].text == list[i].text);
    }
    CHECK(!ctx.has_errors());
  }

  SECTION("a quoted header name ignores escape sequences") {
    CompileContext ctx(rv32());
    ctx.vfs().add_file("/x\\q.h", "found\n");
    ctx.vfs().add_file("/d\\x.h", "too\n");
    ctx.vfs().add_file("/main.c", "#include \"/x\\q.h\"\n#if __has_include(\"d\\x.h\")\n#include \"d\\x.h\"\n#endif\n");
    Preprocessor pp(ctx);
    auto list = preprocess_file(pp, "/main.c");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list) == std::vector<std::string>{"found", "too"});
  }

  SECTION("__has_include and __has_include_next are macros") {
    CHECK(pp_tokens("#ifdef __has_include\nyes\n#endif\n") == std::vector<std::string>{"yes"});

    CompileOptions opts;
    opts.include_dirs = {{"/sys1"}, {"/sys2"}};
    CompileContext ctx(rv32(), opts);
    ctx.vfs().add_file("/sys1/w.h", "#if __has_include_next(<w.h>)\nnext\n#endif\n");
    ctx.vfs().add_file("/sys2/w.h", "");
    ctx.vfs().add_file("/main.c",
                       "#define HDR <w.h>\n"
                       "#if __has_include(HDR) && !__has_attribute(x)\n"
                       "#include HDR\n"
                       "#endif\n");
    Preprocessor pp(ctx);
    auto list = preprocess_file(pp, "/main.c");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list) == std::vector<std::string>{"next"});
  }

  SECTION("#line and GNU line markers set the line and file") {
    CHECK(pp_tokens("# 7 \"g.c\" 1\n__LINE__ __FILE__\n") == std::vector<std::string>{"7", "\"g.c\""});
    CHECK(pp_tokens("#define NUM 010\n#define LINE NUM\n#define FILE \"virt.c\"\n"
                    "#line \\\nLINE FILE\n__LINE__ __FILE__\n") == std::vector<std::string>{"10", "\"virt.c\""});
    // Rows past 65535 saturate in Location.
    CHECK(pp_tokens(std::string(70000, '\n') + "#line 5\n__LINE__\n") == std::vector<std::string>{"5"});
  }

  SECTION("missing and invalid #line numbers leave the previous mapping in effect") {
    CompileContext ctx(rv32());
    Preprocessor pp(ctx);
    const auto list = preprocess_string(pp, "line.c",
                                        "#define BAD 2147483648\n#line 20 \"mapped.c\"\n"
                                        "#line\n#line BAD\n__LINE__ __FILE__\n");
    CHECK(token_texts(list) == std::vector<std::string>{"22", "\"mapped.c\""});
    const auto &diagnostics = ctx.diagnostics();
    REQUIRE(diagnostics.count() == 2);
    auto diagnostic = diagnostics.begin();
    CHECK(diagnostic->second.message == to_string(PPNullaryError::InvalidLineNumber));
    CHECK(diagnostic->first.span.lower() == support::Location(0, 12));
    REQUIRE(diagnostic->second.notes.size() == 1);
    CHECK(diagnostic->second.notes.front().where.span.lower() == support::Location(3, 6));
    ++diagnostic;
    CHECK(diagnostic->second.message == to_string(PPNullaryError::ExpectedLineNumber));
    CHECK(diagnostic->first.span.lower() == support::Location(2, 0));
  }

  SECTION("pragmas other than once stay in the output") {
    CHECK(pp_tokens("#pragma pack(1)\n_Pragma(\"pack(2)\") int x;\n") ==
          std::vector<std::string>{"#", "pragma", "pack", "(", "1", ")", "#", "pragma", "pack", "(", "2", ")", "int",
                                   "x", ";"});
    CHECK(pp_tokens("#define P(x) _Pragma(#x) y\nP(a \"b\")\n") ==
          std::vector<std::string>{"#", "pragma", "a", "\"b\"", "y"});
    CHECK(pp_tokens("#define first changed\n_Pragma(\"first\") # define X 1\nfirst X\n") ==
          std::vector<std::string>{"#", "pragma", "first", "#", "define", "X", "1", "changed", "X"});
  }

  SECTION("malformed _Pragma operands replay tokens through EOF") {
    CompileContext ctx(rv32());
    Preprocessor pp(ctx);
    const auto list = preprocess_string(pp, "pragma.c", "_Pragma(\"first\" # tail\n_Pragma(\"last\"");
    CHECK(token_texts(list) ==
          std::vector<std::string>{"_Pragma", "(", "\"first\"", "#", "tail", "_Pragma", "(", "\"last\""});
    const auto diagnostics = diagnostics_of(ctx);
    REQUIRE(diagnostics.size() == 2);
    for (const auto &diagnostic : diagnostics) CHECK(diagnostic.message == to_string(PPNullaryError::PragmaOperand));
  }
}

TEST_CASE("C directive processor dispatches supplied lines without an open file",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CompileContext ctx(rv32());
  MacroTable macros(ctx.long_arena(), ctx.idents());
  SourceStack sources(ctx, macros);
  const auto file = ctx.sources().find_or_add("directives.c");
  int expansions = 0;
  DirectiveProcessor directives(ctx, macros, sources, [&](std::span<Token> tokens, ExpansionMode mode) {
    ++expansions;
    CHECK(mode == ExpansionMode::Ordinary);
    REQUIRE_FALSE(tokens.empty());
    CHECK(tokens.front().text == "7");
    std::vector<Token> expanded(tokens.begin(), tokens.end());
    expanded.front().text = "12";
    return expanded;
  });
  const auto run = [&](std::string_view text) {
    auto tokens = lex_text(ctx, text, ctx.long_arena());
    REQUIRE_FALSE(tokens.empty());
    for (auto &token : tokens) token.location.file = file;
    return directives.run_directive_line(tokens.front(), std::span(tokens).subspan(1));
  };

  CHECK_FALSE(run("#"));
  CHECK_FALSE(run("#unknown"));
  CHECK_FALSE(run("#define NAME 1"));
  CHECK(macros.contains("NAME"));
  CHECK_FALSE(run("#undef NAME"));
  CHECK_FALSE(macros.contains("NAME"));
  CHECK_FALSE(run("  #undef"));

  CHECK_FALSE(run("# 7 \"mapped.c\" 1"));
  auto next_line = lex_text(ctx, "\nx", ctx.short_arena());
  REQUIRE(next_line.size() == 1);
  auto &next = next_line.front();
  next.location.file = file;
  CHECK(ctx.locations().line_of(next) == 12);
  const auto mapped = ctx.sources().find("mapped.c");
  REQUIRE(mapped);
  CHECK(ctx.locations().file_of(next) == mapped);

  const auto pragma = run("#pragma pack");
  REQUIRE(pragma);
  REQUIRE(pragma->size() == 3);
  CHECK((*pragma)[0].is_punct(Punct::Hash));
  CHECK((*pragma)[1].is_ident(ReservedIdent::Pragma));
  CHECK((*pragma)[2].text == "pack");
  CHECK(expansions == 1);

  const auto &diagnostics = ctx.diagnostics();
  REQUIRE(diagnostics.count() == 2);
  auto diagnostic = diagnostics.begin();
  CHECK(diagnostic->second.message == to_string(PPUnaryError::InvalidDirective, "unknown"));
  ++diagnostic;
  CHECK(diagnostic->first.file == file);
  CHECK(diagnostic->first.span.lower() == support::Location(0, 2));
  CHECK(diagnostic->second.message == to_string(PPNullaryError::ExpectedMacroNameAfterUndef));
}

TEST_CASE("C pragma operands stop after the closing parenthesis or first mismatch",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  const auto [source, consumed, pragma_line] =
      GENERATE(Catch::Generators::table<std::string_view, std::size_t, std::string_view>(
          {{"wrong tail", 1, ""},
           {"(wrong tail", 2, ""},
           {"(\"once\" wrong tail", 3, ""},
           {R"src((L"pack\\value\t") tail)src", 3, R"(#pragma pack\value\t)"},
           {"(\"\") tail", 3, "#pragma "}}));
  CAPTURE(source);
  CompileContext ctx(rv32());
  MacroTable macros(ctx.long_arena(), ctx.idents());
  SourceStack sources(ctx, macros);
  auto tokens = lex_text(ctx, source, ctx.short_arena());
  REQUIRE(tokens.size() == consumed + 1);
  sources.begin_bounded(tokens);

  const auto operand = read_pragma_operand(sources);
  REQUIRE(operand.tokens.size() == consumed);
  for (std::size_t i = 0; i < consumed; ++i) CHECK(operand.tokens[i].text == tokens[i].text);
  REQUIRE(operand.complete == !pragma_line.empty());
  if (operand.complete) CHECK(destringize(operand.tokens[1]) == pragma_line);
  CHECK(sources.pull().tok->text == "tail");
  REQUIRE(sources.pull().tok->is_eof());
  sources.finish_bounded();
}

TEST_CASE("C Preprocessor accepts sources with empty output",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CompileContext ctx(rv32());
  ctx.vfs().add_file("/empty.c", "");
  Preprocessor pp(ctx);
  const auto file_tokens = preprocess_file(pp, "/empty.c");
  CHECK(file_tokens.empty());
  const auto string_tokens = preprocess_string(pp, "empty-string.c", "");
  CHECK(string_tokens.empty());
  CHECK(!ctx.has_errors());
}

TEST_CASE("C Preprocessor open reports why a source cannot be read",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CompileContext ctx(rv32());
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
}

TEST_CASE("C Preprocessor can reopen during an included macro expansion",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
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
  CompileContext ctx(rv32());
  Preprocessor pp(ctx);
  pp.define("S", "\"x\"");
  // Ending on a macro use checks that its lock is released with the tokens it points to.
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

TEST_CASE("C Preprocessor output feeds a TokenBuffer and streams into the writer",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("cursor.c", "#define SQ(x) ((x) * (x))\nint a = SQ(3);\n#include \"missing.h\"\n"));
  lex::TokenBuffer<Token, Preprocessor> cursor(pp);
  PreprocessedWriter writer(ctx, false);
  for (auto tok = cursor.advance(); !tok.is_eof(); tok = cursor.advance()) writer.add(tok);
  CHECK(writer.finish() == "int a = ((3) * (3));\n");
  CHECK(ctx.has_errors());
}

TEST_CASE("C Preprocessor lookahead returns tokens to their source",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  SECTION("feature probes leave the next token pending") {
    CHECK(pp_tokens("__has_attribute x\n__has_builtin(nested(x)) tail\n") ==
          std::vector<std::string>{"0", "x", "0", "tail"});
  }

  SECTION("a function name from a macro can consume a parenthesis from the file") {
    CHECK(pp_tokens("#define ALIAS F\n#define F(x) x\nALIAS(kept) ALIAS(again) tail\n") ==
          std::vector<std::string>{"kept", "again", "tail"});
  }

  SECTION("tokens read again after an unterminated invocation keep their #line mapping") {
    CompileContext ctx(rv32());
    Preprocessor pp(ctx);
    const auto list = preprocess_string(pp, "open.c", "#line 50\n#define F(a) a\nF(1\n");
    REQUIRE(ctx.has_errors());
    std::vector<u32> lines;
    for (const auto &tok : list) lines.push_back(ctx.locations().line_of(tok));
    CHECK(lines == std::vector<u32>{51, 51, 51});
  }
}

TEST_CASE("C Preprocessor #line applies to every inclusion of a file",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  ctx.vfs().add_file("/h.h", "#line 100\nx\n");
  ctx.vfs().add_file("/main.c", "#include \"h.h\"\n#include \"h.h\"\n");
  Preprocessor pp(ctx);
  const auto list = preprocess_file(pp, "/main.c");
  std::vector<u32> lines;
  for (const auto &tok : list) lines.push_back(ctx.locations().line_of(tok));
  CHECK(lines == std::vector<u32>{100, 100});
}

TEST_CASE("C Preprocessor records nested expansions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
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
  CHECK(outer.call_site.file == ctx.sources().find_or_add("main.c"));
  CHECK(outer.call_site.physical_line() == 3);
}

TEST_CASE("C Preprocessor places arguments under their own expansion entries",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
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
  CHECK(!entry.written);
  CHECK(ctx.idents().text(entry.parameter) == "a");
  CHECK(locations.root_expansion(argument) == macro);
  for (std::size_t i = 0; i < 3; ++i) CHECK(locations.line_of(list[i]) == 3);

  // An expanded argument keeps the expansion its tokens had before substitution.
  REQUIRE(list[4].expansion);
  const auto &expanded = std::get<ArgumentExpansion>(locations.expansion(list[4].expansion));
  REQUIRE(list[3].expansion);
  const auto &outer = std::get<MacroExpansion>(locations.expansion(list[3].expansion));
  CHECK(ctx.idents().text(outer.macro_name) == "F");
  CHECK(expanded.parent == list[3].expansion);
  CHECK(expanded.parameter_site == entry.parameter_site);
  CHECK(expanded.parameter_site.span.lower() == support::Location(0, 14));
  CHECK(list[5].expansion == list[3].expansion);
  REQUIRE(expanded.written);
  CHECK(ctx.idents().text(std::get<MacroExpansion>(locations.expansion(expanded.written)).macro_name) == "G");
}

TEST_CASE("C Preprocessor places new tokens under the macro's entry",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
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

TEST_CASE("C Preprocessor reports the expansion chain of an error",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  Preprocessor pp(ctx);
  preprocess_string(pp, "main.c", "#define P(a, b) a ## b\n#define Q P(+, -)\nQ\n");
  REQUIRE(ctx.diagnostics().count(Severity::Error) == 1);
  const auto &notes = ctx.diagnostics().begin()->second.notes;
  REQUIRE(notes.size() == 3);
  CHECK(notes[0].message == "in argument 'a' of macro 'P'");
  CHECK(notes[1].message == "in expansion of macro 'Q'");
  CHECK(notes[2].message == "in expansion of macro 'P'");
}

TEST_CASE("C Preprocessor reports the argument chain of an error",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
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
