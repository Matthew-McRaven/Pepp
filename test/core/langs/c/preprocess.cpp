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

#include "core/langs/c/preprocess.hpp"
#include <catch/catch.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace pepp::tc;
using namespace pepp::tc::c;

std::vector<std::string> token_texts(const Token *head) {
  std::vector<std::string> out;
  for (const Token *t = head; t && t->category != lex::TokenCategory::Eof; t = t->next) out.emplace_back(t->text);
  return out;
}

std::vector<std::string> pp_tokens(std::string_view src, DataLayout layout = DataLayout::rv32(),
                                   CompileOptions opts = {}) {
  CompileContext ctx(layout, std::move(opts));
  Preprocessor pp(ctx);
  auto list = pp.preprocess_string("test.c", std::string(src));
  CHECK(!ctx.has_errors());
  return token_texts(list.head);
}

} // namespace

TEST_CASE("C Preprocessor predefined macros reflect target layout and standard",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  SECTION("Pep/10 IP16L32 big-endian target without atomics") {
    const auto toks = pp_tokens("__pep10__ __BYTE_ORDER__ __SIZEOF_INT__ __SIZEOF_POINTER__ __STDC_NO_ATOMICS__",
                                DataLayout::pep10());
    CHECK(toks == std::vector<std::string>{"1", "4321", "2", "2", "1"});
  }

  SECTION("RV32 ILP32 little-endian target with atomics") {
    CompileContext ctx(DataLayout::rv32());
    Preprocessor pp(ctx);
    CHECK(pp.is_defined("__riscv"));
    CHECK(pp.is_defined("__riscv_xlen"));
    CHECK(!pp.is_defined("__STDC_NO_ATOMICS__"));
    auto list = pp.preprocess_string("rv.c", "__riscv __riscv_xlen __BYTE_ORDER__ __SIZEOF_INT__ __SIZEOF_POINTER__");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list.head) == std::vector<std::string>{"1", "32", "1234", "4", "4"});
  }

  SECTION("C standard version and CLI -D definitions") {
    CompileOptions opts;
    opts.std = CStd::C23;
    CompileContext ctx(DataLayout::rv32(), opts);
    Preprocessor pp(ctx);
    pp.define_cli("FLAG");
    pp.define_cli("VAL=42");
    auto list = pp.preprocess_string("std.c", "__STDC_VERSION__ FLAG VAL");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list.head) == std::vector<std::string>{"202311L", "1", "42"});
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

  SECTION("self-referential and mutually recursive macros stop via hideset") {
    const auto toks = pp_tokens(
        "#define A A + 1\n"
        "#define B C\n"
        "#define C B\n"
        "A B\n");
    CHECK(toks == std::vector<std::string>{"A", "+", "1", "B"});
  }

  SECTION("argument prescan, # stringizing, and chained ## pasting") {
    const auto toks = pp_tokens(
        "#define STR(x) #x\n"
        "#define XSTR(x) STR(x)\n"
        "#define NUM 99\n"
        "#define CAT3(a, b, c) a ## b ## c\n"
        "STR(NUM) XSTR(NUM) CAT3(foo, _, bar)\n");
    CHECK(toks == std::vector<std::string>{"\"NUM\"", "\"99\"", "foo_bar"});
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
}

TEST_CASE("C Preprocessor conditionals and #if constant expression evaluation",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  SECTION("ifdef, elifdef, elifndef, else, and defined") {
    const auto toks = pp_tokens(
        "#define A 1\n"
        "#ifdef B\n"
        "bad1\n"
        "#elifdef A\n"
        "ok1\n"
        "#else\n"
        "bad2\n"
        "#endif\n"
        "#if defined(A) && !defined B\n"
        "ok2\n"
        "#endif\n");
    CHECK(toks == std::vector<std::string>{"ok1", "ok2"});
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
        DataLayout::rv32(), opts);
    CHECK(toks == std::vector<std::string>{"pass"});
  }

  SECTION("short-circuit logical and ternary operators skip division by zero") {
    const auto toks = pp_tokens(
        "#if (0 && (1 / 0)) || (1 || (1 / 0)) && (1 ? 1 : (1 / 0)) && (0 ? (1 / 0) : 1)\n"
        "ok\n"
        "#endif\n");
    CHECK(toks == std::vector<std::string>{"ok"});
  }

  SECTION("#error and #warning record diagnostics") {
    CompileContext ctx(DataLayout::rv32());
    Preprocessor pp(ctx);
    (void)pp.preprocess_string("diag.c",
                               "#warning check this\n"
                               "#error stop now\n");
    REQUIRE(ctx.diagnostics().size() == 2);
    CHECK(ctx.diagnostics()[0].severity == Severity::Warning);
    CHECK(ctx.diagnostics()[0].message == "check this");
    CHECK(ctx.diagnostics()[1].severity == Severity::Error);
    CHECK(ctx.diagnostics()[1].message == "stop now");
  }

  SECTION("invalid tokens are reported only if they survive preprocessing") {
    CompileContext ctx(DataLayout::rv32());
    Preprocessor pp(ctx);
    auto list = pp.preprocess_string("bad.c",
                                     "#if 0\n"
                                     "\"\\x\" @\n"
                                     "#endif\n"
                                     "#warning don't\n"
                                     "'\\x' @\n");
    REQUIRE(ctx.diagnostics().size() == 1);
    CHECK(ctx.diagnostics()[0].message == "don't");

    report_invalid_tokens(list.head, ctx);
    REQUIRE(ctx.diagnostics().size() == 3);
    CHECK(ctx.diagnostics()[1].message == to_string(LexError::InvalidChar));
    CHECK(ctx.diagnostics()[2].message == "stray '@' in program");
  }
}

TEST_CASE("C Preprocessor includes, pragma once, #line, and built-ins",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  SECTION("quoted, angled, computed #include, __has_include, and #pragma once") {
    CompileOptions opts;
    opts.system_include_dirs.push_back("/sys");
    CompileContext ctx(DataLayout::rv32(), opts);
    ctx.vfs().add_file("/sys/once.h", "#pragma once\nint x;\n");
    ctx.vfs().add_file("/proj/local.h", "#define FROM_LOCAL 7\n");
    ctx.vfs().add_file("/proj/main.c",
                       "#include <once.h>\n"
                       "#include <once.h>\n"
                       "#define HDR \"local.h\"\n"
                       "#include HDR\n"
                       "#if __has_include(<once.h>) && !__has_include(<missing.h>)\n"
                       "FROM_LOCAL\n"
                       "#endif\n");

    Preprocessor pp(ctx);
    auto list = pp.preprocess_file("/proj/main.c");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list.head) == std::vector<std::string>{"int", "x", ";", "7"});
  }

  SECTION("#include_next skips the current system directory") {
    CompileOptions opts;
    opts.system_include_dirs = {"/sys1", "/sys2"};
    CompileContext ctx(DataLayout::rv32(), opts);
    ctx.vfs().add_file("/sys1/wrap.h", "int first;\n#include_next <wrap.h>\n");
    ctx.vfs().add_file("/sys2/wrap.h", "int second;\n");
    ctx.vfs().add_file("/main.c", "#include <wrap.h>\n");

    Preprocessor pp(ctx);
    auto list = pp.preprocess_file("/main.c");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list.head) == std::vector<std::string>{"int", "first", ";", "int", "second", ";"});
  }

  SECTION("#line, call-site __LINE__/__FILE__, __COUNTER__, and __INCLUDE_LEVEL__") {
    CompileContext ctx(DataLayout::rv32());
    ctx.vfs().add_file("/sub.h", "__INCLUDE_LEVEL__\n");
    ctx.vfs().add_file("/top.c",
                       "#define HERE __LINE__\n"
                       "#line 100 \"virt.c\"\n"
                       "HERE __FILE__ __COUNTER__ __COUNTER__ __INCLUDE_LEVEL__\n"
                       "#include \"sub.h\"\n");

    Preprocessor pp(ctx);
    auto list = pp.preprocess_file("/top.c");
    CHECK(!ctx.has_errors());
    CHECK(token_texts(list.head) == std::vector<std::string>{"100", "\"virt.c\"", "0", "1", "0", "1"});
  }

  SECTION("format_preprocessed emits plain text and optional #line markers") {
    CompileContext ctx(DataLayout::rv32());
    Preprocessor pp(ctx);
    auto list = pp.preprocess_string("fmt.c",
                                     "#define VAL 5\n"
                                     "int a = VAL;\n");
    CHECK(!ctx.has_errors());
    CHECK(format_preprocessed(list.head, ctx, false) == "int a = 5;\n");
    CHECK(format_preprocessed(list.head, ctx, true) == "# 2 \"fmt.c\"\nint a = 5;\n");
  }
}

// Each section expects slimcc's result.
TEST_CASE("C Preprocessor parity with slimcc", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  SECTION("a # produced by macro expansion does not start a directive") {
    CHECK(pp_tokens("#define H #\nH define X 1\nX\n") == std::vector<std::string>{"#", "define", "X", "1", "X"});
  }

  SECTION("each argument is expanded once") {
    CHECK(pp_tokens("#define TWICE(x) x x\nTWICE(__COUNTER__)\n") == std::vector<std::string>{"0", "0"});
  }

  SECTION("excess macro arguments are an error and are not emitted") {
    CompileContext ctx(DataLayout::rv32());
    Preprocessor pp(ctx);
    auto list = pp.preprocess_string("args.c", "#define F(a) a\nF(1, 2) x\n");
    CHECK(ctx.has_errors());
    CHECK(token_texts(list.head) == std::vector<std::string>{"1", "x"});
  }
}
