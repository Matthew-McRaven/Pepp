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
#include <spdlog/spdlog.h>
#include <string>
#include <vector>
#include "core/driver/figure_build.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/fragment.hpp"

namespace {
struct PepToolchain : public pepp::BuiltinRegistry::Toolchain {
  std::any build_os(const pepp::Figure &os) override {
    const auto book = os.book().lock();
    if (book == nullptr) return {};
    const auto replacement = pepp::tc::find_replacement_os(os);
    const pepp::Figure *linked = replacement ? replacement.get() : &os;
    auto ret = pepp::tc::link_pep_os(*linked, *book);
    if (!ret.executable || !ret.executable->ok()) SPDLOG_WARN("OS {} failed to build", linked->name_full());
    return ret;
  }

  std::any build_user(const std::any &os, const pepp::Figure &figure, const pepp::Fragment &source) override {
    const auto *linked = std::any_cast<pepp::tc::LinkedOS>(&os);
    if (linked == nullptr || !linked->executable || !linked->executable->ok()) return {};
    auto user = std::make_shared<pepp::tc::ExecutableResult>(
        pepp::tc::link_pep_user(figure.name_full(), source.contents(), *linked));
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
struct PepListingFormatter : public pepp::BuiltinRegistry::Formatter {
  explicit PepListingFormatter(pepp::tc::ListingKind kind) : kind(kind) {}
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

struct PepObjectCodeFormatter : public pepp::BuiltinRegistry::Formatter {
  // Pep/9 object code in the book ends in zz, and Pep/10's does not.
  explicit PepObjectCodeFormatter(bool terminated) : terminated(terminated) {}
  std::string operator()(std::any assembled) override {
    auto *user = built(assembled);
    if (user == nullptr) return "";
    const auto object_code = pepp::tc::pep_object_code(*user, terminated);
    if (!object_code) {
      SPDLOG_WARN("Could not flatten object code: {}", object_code.error());
      return "";
    }
    return *object_code;
  }
  bool terminated;
};
} // namespace

std::shared_ptr<pepp::BuiltinRegistry>
pepp::registry_with_toolchains(std::unique_ptr<BuiltinRegistry::FilesystemProvider> fs) {
  auto ret = std::make_shared<BuiltinRegistry>(std::move(fs));
  using tc::ListingKind;
  for (const auto arch : {Architecture::PEP9, Architecture::PEP10}) {
    ret->add_toolchain(arch, std::make_unique<PepToolchain>());
    ret->add_formatter(arch, "pepl", std::make_unique<PepListingFormatter>(ListingKind::Assembler));
    ret->add_formatter(arch, "pepo", std::make_unique<PepObjectCodeFormatter>(arch == Architecture::PEP9));
    ret->add_formatter(arch, "peph", std::make_unique<PepListingFormatter>(ListingKind::Hex));
    ret->add_formatter(arch, "pepb", std::make_unique<PepListingFormatter>(ListingKind::Binary));
  }
  return ret;
}
