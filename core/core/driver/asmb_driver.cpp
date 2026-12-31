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

#include "core/driver/asmb_driver.hpp"
#include <type_traits>
#include <utility>
#include "core/compile/symbol/value.hpp"

namespace pepp::tc {

FormattingOptions default_formatting(Architecture arch) {
  FormattingOptions ret;
  if (arch == Architecture::PEP10) ret.listing_options.list_macro_definitions = true;
  return ret;
}

DriverResult assemble(const DriverOptions &options, const FormattingOptions &fmt, std::string source) {
  const auto disp = [&](auto &&arch_options) -> DriverResult {
    using Options = std::decay_t<decltype(arch_options)>;
    if constexpr (std::is_same_v<Options, RISCVDriverOptions>)
      return assemble_riscv(arch_options, fmt, std::move(source));
    else if constexpr (std::is_same_v<Options, Pep10DriverOptions>)
      return assemble_pep10(arch_options, fmt, std::move(source));
    else if constexpr (std::is_same_v<Options, Pep9DriverOptions>)
      return assemble_pep9(arch_options, fmt, std::move(source));
  };
  return std::visit(disp, options);
}

std::expected<std::vector<std::string>, std::string> DriverResult::listing(asmb::ListingKind kind) {
  const auto it = listings.find(kind);
  if (it == listings.end())
    return std::unexpected("the listing was not requested, or assembly failed before generating object code");
  return format_listing(to_input_elf(*_elf), it->second);
}

void inject_symdefs(std::span<const std::pair<std::string, u32>> symdefs, core::symbol::LeafTable &symtab,
                    u8 byte_width) {
  for (const auto &[name, value] : symdefs) {
    auto *s = symtab.define(name);
    auto _bits = bits::MaskedBits{.byteCount = byte_width, .bitPattern = value, .mask = bits::mask(byte_width)};
    s->value = std::make_shared<core::symbol::ConstantValue>(_bits);
    s->binding = core::symbol::Binding::Weak;
  }
}

} // namespace pepp::tc
