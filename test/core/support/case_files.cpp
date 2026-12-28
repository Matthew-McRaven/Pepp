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
#include "case_files.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <string_view>
#include <utility>
#include "core/integers.h"
#include "core/resources/tar_filesystem_provider.hpp"
#include "fmt/format.h"

extern "C" {
extern const u8 *const pepp_test_core_cases_tar_zst_data;
extern const std::size_t pepp_test_core_cases_tar_zst_size;
}

namespace {

const pepp::TarFilesystemProvider &embedded_cases() {
  static const auto instance =
      pepp::TarFilesystemProvider::embedded({pepp_test_core_cases_tar_zst_data, pepp_test_core_cases_tar_zst_size});
  return *instance;
}

void write_file(const std::filesystem::path &path, std::string_view text) {
  std::ofstream file(path, std::ios::binary);
  file << text;
  REQUIRE(file.flush());
}

// Consumes and returns the first line, without its '\n'.
std::string_view read_line(std::string_view &text) {
  const auto line = text.substr(0, text.find('\n'));
  text.remove_prefix(std::min(line.size() + 1, text.size()));
  return line;
}

std::vector<std::string> nonempty_lines(std::string_view text) {
  std::vector<std::string> lines;
  while (!text.empty())
    if (const auto line = read_line(text); !line.empty()) lines.emplace_back(line);
  return lines;
}

struct LinePattern {
  std::string text;
  // Is nullopt for "#...", which matches any number of lines.
  std::optional<std::regex> regex;
};

std::vector<LinePattern> parse_patterns(std::string_view expected) {
  std::vector<LinePattern> patterns;
  for (const auto &line : nonempty_lines(expected)) {
    if (line == "#...") patterns.emplace_back(line, std::nullopt);
    else if (!line.starts_with('#')) patterns.emplace_back(line, std::regex(line));
  }
  return patterns;
}

struct MatchProgress {
  const std::vector<LinePattern> &patterns;
  // reached[p] is true if the first p patterns match the lines read so far.
  std::vector<bool> reached = std::vector<bool>(patterns.size() + 1);
  std::size_t furthest_pattern = 0, furthest_line = 0;

  // Also reaches the patterns behind each "#...", since it may match zero lines.
  void reach(std::size_t pattern, std::size_t line) {
    reached[pattern] = true;
    while (pattern < patterns.size() && !patterns[pattern].regex) reached[++pattern] = true;
    if (pattern <= furthest_pattern) return;
    furthest_pattern = pattern;
    furthest_line = line;
  }
};

} // namespace

std::vector<std::string> case_files::list(const std::string &directory, const std::string &extension) {
  auto paths = embedded_cases().enumerate_files(directory);
  std::erase_if(paths, [&](const std::string &path) {
    return !path.ends_with(extension) || path.ends_with(".expected" + extension);
  });
  INFO(directory);
  REQUIRE(!paths.empty());
  std::ranges::sort(paths);
  return paths;
}

std::optional<std::string> case_files::expected_path(const std::string &input, std::string_view target,
                                                     std::string_view extension) {
  const auto stem = input.substr(0, input.rfind('.'));
  const auto path = fmt::format("{}.{}.expected.{}", stem, target, extension);
  if (embedded_cases().read_file(path)) return path;
  else return std::nullopt;
}

std::string case_files::expected_path(const std::string &input) {
  const auto dot = input.rfind('.');
  return input.substr(0, dot) + ".expected" + input.substr(dot);
}

std::string case_files::read(const std::string &path) {
  const auto text = embedded_cases().read_file(path);
  INFO(path);
  REQUIRE(text);
  return *text;
}

void case_files::check_text(const std::string &expected_path, const std::string &text) {
  if (const char *directory = std::getenv("PEPP_TEST_RECORD"))
    return write_file(std::filesystem::path(directory) / expected_path, text);
  const auto expected = read(expected_path);
  std::string_view actual_lines = text, expected_lines = expected;
  INFO(expected_path);
  for (std::size_t line = 1; !actual_lines.empty() || !expected_lines.empty(); ++line) {
    INFO("line " << line);
    REQUIRE(read_line(actual_lines) == read_line(expected_lines));
  }
  // Catch a missing or extra final newline, which the loop ignores.
  CHECK(text.size() == expected.size());
}

std::string case_files::regexp_diff(const std::string &text, const std::string &expected) {
  const auto lines = nonempty_lines(text);
  const auto patterns = parse_patterns(expected);
  MatchProgress progress{patterns};
  progress.reach(0, 0);
  for (std::size_t line = 0; line < lines.size(); ++line) {
    const auto previous = std::exchange(progress.reached, std::vector<bool>(patterns.size() + 1));
    for (std::size_t p = 0; p < patterns.size(); ++p) {
      if (!previous[p]) continue;
      else if (!patterns[p].regex) progress.reach(p, line + 1);
      else if (std::regex_match(lines[line], *patterns[p].regex)) progress.reach(p + 1, line + 1);
    }
  }
  if (progress.reached.back()) return "";
  return fmt::format("expected: {}\nactual: {}",
                     progress.furthest_pattern < patterns.size() ? patterns[progress.furthest_pattern].text
                                                                 : "end of text",
                     progress.furthest_line < lines.size() ? lines[progress.furthest_line] : "end of text");
}

TEST_CASE("regexp_diff matches each pattern against one line", "[scope:core][kind:unit][arch:*]") {
  using case_files::regexp_diff;
  const std::string text = "a 1\nb\n\na 2\nc\n";
  for (const auto *expected : {"a 1\nb\na 2\nc\n", "# comment\na \\d+\n\n#...\nc", "#...\na 2\n#...\nc\n#...\n"}) {
    INFO(expected);
    CHECK(regexp_diff(text, expected) == "");
  }
  CHECK(regexp_diff(text, "a\n#...\n") == "expected: a\nactual: a 1");
  CHECK(regexp_diff(text, "#...\na 2\n") == "expected: end of text\nactual: c");
  CHECK(regexp_diff(text, "#...\nc\nd\n") == "expected: d\nactual: end of text");
  CHECK(regexp_diff(text, "#...\na 2\n#...\nb\n#...\n") == "expected: b\nactual: c");
}
