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
    // The Pep/10 loader writes object code from address 0, so the bytes must start there. Its addresses are 16 bits.
    const auto bytes =
        std::visit([](const auto &file) { return pepp::bts::flatten_segments(*file, 0x10000); }, user->open());
    if (!bytes) {
      SPDLOG_WARN("Could not flatten object code: {}", bytes.error());
      return "";
    }
    // Pep/10 object code has no zz terminator.
    return pepp::tc::format_object_code(*bytes, 16, false);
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
