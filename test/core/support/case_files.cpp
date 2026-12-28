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
#include "./case_files.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string_view>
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
