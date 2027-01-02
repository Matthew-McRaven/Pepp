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
#include "core/compile/ir_tac/tac_form.hpp"
#include <algorithm>
#include <array>
#include <utility>
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::tac {
namespace {

struct TACFormName {
  TACForm form;
  std::string_view name;
};

constexpr std::array tac_form_names{
    TACFormName{TACForm::NonSSA, "non_ssa"},
    TACFormName{TACForm::SSA, "ssa"},
    TACFormName{TACForm::NonStrictSSA, "non_strict_ssa"},
    TACFormName{TACForm::OutOfSSA, "out_of_ssa"},
    TACFormName{TACForm::MachineSSA, "machine_ssa"},
    TACFormName{TACForm::NoVRegs, "no_vregs"},
};
static_assert(bits::in_enum_order(tac_form_names, &TACFormName::form));
static_assert(tac_form_names.size() == std::to_underlying(TACForm::Count));

} // namespace

std::string_view to_string(TACForm form) noexcept {
  const auto index = static_cast<std::size_t>(form);
  return index < tac_form_names.size() ? tac_form_names[index].name : "<<UNKNOWN FORM>>";
}

std::optional<TACForm> find_tac_form(std::string_view name) noexcept {
  const auto it = std::ranges::find(tac_form_names, name, &TACFormName::name);
  if (it == tac_form_names.end()) return std::nullopt;
  return it->form;
}

} // namespace pepp::tc::tac
