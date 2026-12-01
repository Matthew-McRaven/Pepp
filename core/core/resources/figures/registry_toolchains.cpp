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

#include "core/resources/figures/registry_toolchains.hpp"
#include <map>
#include <spdlog/spdlog.h>
#include <string>
#include <variant>
#include <vector>
#include "core/driver/figure_build.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/fragment.hpp"

namespace {
struct Pep10Toolchain : public pepp::BuiltinRegistry::Toolchain {
  std::any build_os(const pepp::Figure &os) override {
    static const std::map<std::string, std::string> replacements{{"pep10os", "nuos"}, {"pep10baremetal", "nubm"}};
    const auto book = os.book().lock();
    if (book == nullptr) return {};
    const pepp::Figure *linked = &os;
    std::shared_ptr<const pepp::Figure> replacement;
    if (const auto it = replacements.find(os.name_figure()); it != replacements.end()) {
      replacement = book->find_figure("os", it->second);
      if (replacement == nullptr) {
        SPDLOG_WARN("No replacement {} for OS {}", it->second, os.name_full());
        return {};
      }
      linked = replacement.get();
    }
    auto ret = pepp::tc::link_pep10_os(*linked, *book);
    if (!ret.executable || !ret.executable->ok()) SPDLOG_WARN("OS {} failed to build", linked->name_full());
    return ret;
  }

  std::any build_user(const std::any &os, const pepp::Figure &figure, const pepp::Fragment &source) override {
    const auto *linked = std::any_cast<pepp::tc::LinkedPep10OS>(&os);
    if (linked == nullptr || !linked->executable || !linked->executable->ok()) return {};
    auto user = std::make_shared<pepp::tc::ExecutableResult>(
        pepp::tc::link_pep10_user(figure.name_full(), source.contents(), *linked));
    if (!user->ok()) SPDLOG_WARN("Figure {} failed to build", figure.name_full());
    return user;
  }
};

// Returns the built program, or null if it failed to build.
pepp::tc::ExecutableResult *built(std::any &assembled) {
  auto *user = std::any_cast<std::shared_ptr<pepp::tc::ExecutableResult>>(&assembled);
  return user != nullptr && (*user)->ok() ? user->get() : nullptr;
}

// Formats a pepl, or a peph or pepb listing as in CS6E chapter 4.
struct Pep10ListingFormatter : public pepp::BuiltinRegistry::Formatter {
  explicit Pep10ListingFormatter(pepp::tc::ListingKind kind) : kind(kind) {}
  std::string operator()(std::any assembled) override {
    auto *user = built(assembled);
    if (user == nullptr) return "";
    const auto listing = user->listing(0, kind);
    if (!listing) return "";
    std::string ret;
    for (const auto &line : *listing) ret += (ret.empty() ? "" : "\n") + line;
    return ret;
  }
  pepp::tc::ListingKind kind;
};

struct Pep10ObjectCodeFormatter : public pepp::BuiltinRegistry::Formatter {
  std::string operator()(std::any assembled) override {
    auto *user = built(assembled);
    if (user == nullptr) return "";
    // Concatenate allocated sections in address order. NOBITS sections load as zeros.
    std::map<u64, u8> by_address;
    const auto read = [&](const auto &file) {
      using namespace pepp::bts;
      for (u16 index = 1; index < file->section_headers.size(); ++index) {
        const auto &header = file->section_headers[index];
        if (!(u64(header.sh_flags) & bits::to_underlying(SectionFlags::SHF_ALLOC))) continue;
        const u64 address = header.sh_addr;
        if (u32(header.sh_type) == bits::to_underlying(SectionTypes::SHT_NOBITS)) {
          for (u64 it = 0; it < u64(header.sh_size); ++it) by_address[address + it] = 0;
        } else {
          const auto bytes = section_bytes(*file, index);
          for (u64 it = 0; it < bytes.size(); ++it) by_address[address + it] = bytes[it];
        }
      }
    };
    std::visit(read, user->open());
    std::vector<u8> bytes;
    bytes.reserve(by_address.size());
    for (const auto &[address, byte] : by_address) bytes.push_back(byte);
    // Pep/10 object code has no zz terminator.
    return pepp::tc::format_object_code(bytes, 16, false);
  }
};
} // namespace

std::shared_ptr<pepp::BuiltinRegistry>
pepp::registry_with_toolchains(std::unique_ptr<BuiltinRegistry::FilesystemProvider> fs) {
  auto ret = std::make_shared<BuiltinRegistry>(std::move(fs));
  ret->add_toolchain(Architecture::PEP10, std::make_unique<Pep10Toolchain>());
  ret->add_formatter(Architecture::PEP10, "pepl", std::make_unique<Pep10ListingFormatter>(tc::ListingKind::Assembler));
  ret->add_formatter(Architecture::PEP10, "pepo", std::make_unique<Pep10ObjectCodeFormatter>());
  ret->add_formatter(Architecture::PEP10, "peph", std::make_unique<Pep10ListingFormatter>(tc::ListingKind::Hex));
  ret->add_formatter(Architecture::PEP10, "pepb", std::make_unique<Pep10ListingFormatter>(tc::ListingKind::Binary));
  return ret;
}
