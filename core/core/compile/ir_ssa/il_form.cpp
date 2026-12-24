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
#include "core/compile/ir_ssa/il_form.hpp"
#include <algorithm>
#include <array>
#include <utility>
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::ssa {
namespace {

struct IlFormName {
  IlForm form;
  std::string_view name;
};

constexpr std::array il_form_names{
    IlFormName{IlForm::General, "general"},
    IlFormName{IlForm::SSA, "ssa"},
    IlFormName{IlForm::SSADominanceBroken, "ssa_dominance_broken"},
    IlFormName{IlForm::TAC, "tac"},
};
static_assert(bits::in_enum_order(il_form_names, &IlFormName::form));
static_assert(il_form_names.size() == std::to_underlying(IlForm::Count));

} // namespace

std::string_view il_form_name(IlForm form) noexcept {
  const auto index = static_cast<std::size_t>(form);
  return index < il_form_names.size() ? il_form_names[index].name : "<<UNKNOWN FORM>>";
}

std::optional<IlForm> find_il_form(std::string_view name) noexcept {
  const auto it = std::ranges::find(il_form_names, name, &IlFormName::name);
  if (it == il_form_names.end()) return std::nullopt;
  return it->form;
}

} // namespace pepp::tc::ssa
