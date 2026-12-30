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

#include "core/link/link_options.hpp"
#include <algorithm>
#include <catch.hpp>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>
#include "./helpers.hpp"
#include "core/link/diagnostics_describe.hpp"
#include "core/link/linker_passes.hpp"
#include "core/link/script_inputs.hpp"

#if (defined(__unix__) || defined(__APPLE__)) && !defined(__EMSCRIPTEN__)
#include <cerrno>
#include <sys/mman.h>
#define PEPP_TEST_MSYNC

namespace {
bool fail_msync = false;
}

// Replaces the C library's msync, so that a test can make it fail.
extern "C" int msync(void *, size_t, int) {
  if (!fail_msync) return 0;
  errno = EIO;
  return -1;
}
#endif

namespace {
using namespace link_test;
using std::filesystem::path;

LinkOptions options_of(auto &&...inputs) {
  LinkOptions ret;
  (ret.inputs.push_back({std::forward<decltype(inputs)>(inputs)}), ...);
  return ret;
}

void write_text(const std::string &fname, std::string_view text) { std::ofstream(fname) << text; }

std::vector<std::string> messages_of(const LinkContext &context) {
  std::vector<std::string> ret;
  for (const auto &diagnostic : context.diagnostics) ret.push_back(describe(context, diagnostic));
  return ret;
}

// Returns true if a link left its temporary output in the current directory.
bool has_temporary_output() {
  namespace fs = std::filesystem;
  return std::ranges::any_of(fs::directory_iterator(fs::current_path()),
                             [](const fs::directory_entry &entry) { return entry.path().extension() == ".pld"; });
}
} // namespace

TEST_CASE("e2e linking", "[scope:core][scope:core.link][kind:unit][arch:*]") {
  using enum SymbolBinding;
  using enum SymbolType;
  write_bytes("link_options_a.o", bytes_of({{"main", true}, {"needed", false}, {"also", false}}));
  write_bytes("link_options_lib.a", archive_bytes_of({{{"needed", true}, {"missing", false}}}));
  auto in_memory = archive_of({{{"also", true}}});

  // The class comes from the first input's member. a.o is linked twice.
  const auto result =
      do_link(options_of(path("link_options_lib.a"), path("link_options_a.o"), to_input_archive(in_memory).value(),
                         object_of({{"t", true, STB_GLOBAL, STT_TLS}}),
                         object_of({{"t", false, STB_GLOBAL, STT_OBJECT}}), path("link_options_a.o")));
  // Non-fatal errors do not stop the link, which still writes the in-memory output. The member's missing is not an
  // error, since no relocation uses it.
  CHECK(result.diagnostics.count(Severity::Fatal) == 0);
  CHECK(result.output);
  CHECK(messages_of(result) ==
        std::vector<std::string>{
            "t: TLS definition in <memory> mismatches non-TLS reference in <memory>",
            "link_options_a.o: multiple definition of `main'; link_options_a.o: first defined here"});

  // A fatal error stops the link.
  const auto missing = do_link(options_of(object_of({{"a", true}}), path("link_options_missing.o")));
  CHECK(entries_of(missing.diagnostics) ==
        std::vector<Diagnostic>{{Severity::Fatal, InputGroupError::Code::CannotOpen, LinkInputID{1}}});
  CHECK(messages_of(missing) == std::vector<std::string>{"link_options_missing.o: cannot open file"});
  CHECK(messages_of(do_link(options_of(path("link_options_missing.o")))) ==
        std::vector<std::string>{"link_options_missing.o: cannot open file"});
  CHECK(messages_of(do_link(options_of())) == std::vector<std::string>{"no ELF input files"});
}

TEST_CASE("Existing files don't break the temporary+rewrite trick", "[scope:core][scope:core.link][kind:int][arch:*]") {
  write_bytes("link_output_a.o", bytes_of({{"main", true}}));
  LinkOptions options = options_of(path("link_output_a.o"));
  options.output = path("link_output_a.o");
  const auto result = do_link(std::move(options));
  CHECK_FALSE(has_temporary_output());
  CHECK(result.ok());
  REQUIRE(result.output);
  CHECK(PackedInputElfFile<ElfBits::b32, ElfEndian::le>(result.output).header.e_type ==
        bits::to_underlying(ElfFileType::ET_EXEC));
}

#ifdef PEPP_TEST_MSYNC
TEST_CASE("A failed flush keeps the old output file", "[scope:core][scope:core.link][kind:int][arch:*][!throws]") {
  write_bytes("link_flush_a.o", bytes_of({{"main", true}}));
  write_text("link_flush.out", "old");
  LinkOptions options = options_of(path("link_flush_a.o"));
  options.output = path("link_flush.out");
  fail_msync = true;
  const auto result = do_link(std::move(options));
  fail_msync = false;
  CHECK(messages_of(result) == std::vector<std::string>{"link_flush.out: cannot write output file"});
  CHECK(std::filesystem::file_size("link_flush.out") == 3);
  CHECK_FALSE(has_temporary_output());
}
#endif

TEST_CASE("linker scripts", "[scope:core][scope:core.link][kind:unit][arch:*]") {
  write_bytes("link_script_a.o", bytes_of({{"a", true}}));
  write_bytes("link_script_b.o", bytes_of({{"a", true}, {"b", true}}));
  write_text("link_script_t.ld", "ENTRY(b) GROUP(link_script_b.o)");
  write_text("link_script_plain.ld", "INPUT(link_script_a.o)\nENTRY(a)");

  // A -T script and a plain script are each replaced INPUT/GROUP files.
  const auto result = do_link(options_of(LinkInput::Script{path("link_script_t.ld")}, path("link_script_plain.ld")));
  // Both objects define a; b.o must be linked first.
  CHECK(messages_of(result) ==
        std::vector<std::string>{"link_script_a.o: multiple definition of `a'; link_script_b.o: first defined here"});
  CHECK(result.input_names == std::vector<std::string>{"link_script_b.o", "link_script_a.o"});
  // Commands are kept in input order, including INPUT and GROUP.
  CHECK(to_string(result.script) == "ENTRY(b)\nGROUP(link_script_b.o)\nINPUT(link_script_a.o)\nENTRY(a)\n"
                                    "SECTIONS\n{\n  .text :\n  {\n    *(.text)\n  }\n}\n");

  // A nested script's files take the place of its INPUT, but its commands follow the outer script's.
  write_text("link_script_outer.ld", "y = 1; INPUT(link_script_nested.ld) y = 3;");
  write_text("link_script_nested.ld", "y = 2; INPUT(link_script_a.o)");
  Diagnostics diagnostics;
  const auto parsed =
      parse_scripts(diagnostics, options_of(path("link_script_b.o"), path("link_script_outer.ld")).inputs);
  CHECK(diagnostics.size() == 0);
  REQUIRE(parsed.inputs.size() == 2);
  CHECK(std::get<LinkInput::Opened>(parsed.inputs[1].source).path == path("link_script_a.o"));
  CHECK(to_string(parsed.script) == "y = 1;\nINPUT(link_script_nested.ld)\ny = 3;\ny = 2;\nINPUT(link_script_a.o)\n");
}

TEST_CASE("linker script errors", "[scope:core][scope:core.link][kind:unit][arch:*][!throws]") {
  write_text("link_script_bad.ld", "ENTRY(");
  CHECK(messages_of(do_link(options_of(path("link_script_bad.ld")))) ==
        std::vector<std::string>{"link_script_bad.ld:1:7: expected a name"});
}
