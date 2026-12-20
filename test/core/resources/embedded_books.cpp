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

#include <catch.hpp>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include <zstd.h>
#include "core/architectures.hpp"
#include "core/formats/tar/packed_tar.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/figures/embedded_books.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/fragment.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"

namespace {
// Wrap a string in a BlockStorage for PackedGrowableTar tests.
std::shared_ptr<const pepp::bts::AStorage> make_storage(std::string_view text) {
  auto storage = std::make_shared<pepp::bts::BlockStorage>();
  storage->append(bits::as_u8_span(text));
  return storage;
}
} // namespace

TEST_CASE("TarFilesystemProvider drives BuiltinRegistry", "[scope:core][scope:core.io][kind:unit][arch:*]") {
  CHECK(pepp::TarFilesystemProvider::normalize_path("") == "");
  CHECK(pepp::TarFilesystemProvider::normalize_path("/a//b/../c/") == "a/c");
  CHECK(!pepp::TarFilesystemProvider::normalize_path("a/../../b").has_value());

  pepp::bts::PackedGrowableTar writer;
  REQUIRE(writer.add_file("csde/toc.json", make_storage(R"({"bookName":"Test","dbVersion":"2"})")).has_value());
  REQUIRE(writer
              .add_file("csde/os/manifest.json",
                        make_storage(R"({"version":2,"type":"figure","name":"os:pep10os","arch":"pep10",)"
                                     R"("abstraction":"OS4","isOS":true,"fragments":[)"
                                     R"({"name":"pep","format":"pep","isDefault":true,"from":{"file":"os.pep"}}]})"))
              .has_value());
  REQUIRE(writer.add_file("csde/os/os.pep", make_storage(".BURN 0xFFFF\n.END\n")).has_value());
  REQUIRE(writer
              .add_file("csde/ch05/fig0503/manifest.json",
                        make_storage(R"({"version":2,"type":"figure","name":"05:03","arch":"pep10",)"
                                     R"("abstraction":"ASMB3","default_os":"os:pep10os","tests":["io0"],)"
                                     R"("fragments":[{"name":"pep","format":"pep","isDefault":true,)"
                                     R"("from":{"file":"{ch}{fig}.pep"}}]})"))
              .has_value());
  REQUIRE(writer.add_file("csde/ch05/fig0503/0503.pep", make_storage("LDBA 'H',i\n.END\n")).has_value());
  REQUIRE(writer.add_file("csde/ch05/fig0503/io0/input.txt", make_storage("in\n")).has_value());
  REQUIRE(writer.add_file("csde/ch05/fig0503/io0/output.txt", make_storage("Hi\n")).has_value());

  auto tar = pepp::bts::to_input_tar(writer);
  REQUIRE(tar.has_value());

  auto provider = pepp::TarFilesystemProvider::from_tar(std::move(*tar), true);
  CHECK(provider->using_external_figures());
  CHECK(provider->dir_of("csde/ch05") == "csde/ch05");
  CHECK(provider->dir_of("csde/ch05/fig0503/manifest.json") == "csde/ch05/fig0503");
  CHECK(provider->join("../os/os.pep", "csde/ch05") == "csde/os/os.pep");
  CHECK(provider->read_file(provider->join("../../escape", "csde")).empty());

  pepp::BuiltinRegistry reg(std::move(provider));
  CHECK(reg.using_external_figures());
  REQUIRE(reg.books().size() == 1);
  const auto book = reg.find_book("Test");
  REQUIRE(book != nullptr);
  const auto fig = book->find_figure("05", "03");
  REQUIRE(fig != nullptr);
  CHECK(fig->arch() == pepp::Architecture::PEP10);
  CHECK(fig->default_fragment_text() == "LDBA 'H',i\n.END\n");
  REQUIRE(fig->default_os() != nullptr);
  CHECK(fig->default_os()->name_figure() == "pep10os");
  REQUIRE(fig->tests().size() == 1);
  CHECK(fig->tests().front()->input == "in\n");
  CHECK(fig->tests().front()->output == "Hi\n");
}

#if PEPP_HAS_EMBEDDED_BOOKS
TEST_CASE("Embedded books.tar.zst decompresses into a valid TAR archive", "[scope:core][scope:core.io][kind:int][arch:*]") {
  const auto compressed = pepp::embedded_books_tar_zst();
  REQUIRE(!compressed.empty());

  const unsigned long long raw_size = ZSTD_getFrameContentSize(compressed.data(), compressed.size());
  REQUIRE(raw_size != ZSTD_CONTENTSIZE_ERROR);
  REQUIRE(raw_size != ZSTD_CONTENTSIZE_UNKNOWN);

  std::vector<u8> tar_bytes(static_cast<std::size_t>(raw_size));
  const std::size_t decoded = ZSTD_decompress(tar_bytes.data(), tar_bytes.size(), compressed.data(), compressed.size());
  REQUIRE(!ZSTD_isError(decoded));
  REQUIRE(decoded == tar_bytes.size());

  const auto tar = pepp::bts::PackedInputTar::open(bits::span<const u8>{tar_bytes});
  REQUIRE(tar.has_value());

  std::set<std::string> files;
  for (const auto &entry : tar->entries()) {
    REQUIRE(entry.has_value());
    if (entry->type == pepp::bts::TarEntryType::Regular) files.insert(entry->name);
  }
  CHECK(files.contains("cs4e/toc.json"));
  CHECK(files.contains("cs5e/toc.json"));
  CHECK(files.contains("cs6e/toc.json"));
  CHECK(files.contains("cs6e/ch05/fig0503/manifest.json"));

  pepp::BuiltinRegistry builtins(pepp::TarFilesystemProvider::embedded());
  CHECK(!builtins.using_external_figures());
  REQUIRE(builtins.books().size() == 3);
  const auto cs6e = builtins.find_book(pepp::edition_name(6));
  REQUIRE(cs6e != nullptr);
  CHECK(!cs6e->figures().empty());
  CHECK(!cs6e->macros().empty());
  const auto fig0503 = cs6e->find_figure("05", "03");
  REQUIRE(fig0503 != nullptr);
  CHECK(fig0503->default_os() != nullptr);
  CHECK(!fig0503->tests().empty());
}
#endif
