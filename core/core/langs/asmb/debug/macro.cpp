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

#include "core/langs/asmb/debug/macro.hpp"
#include <variant>

std::string pepp::tc::asmb::detail::define_string(const MacroDefinition &definition) {
  std::vector<std::string> parameters;
  for (const auto &[name, default_value] : definition.parameters) {
    // A name containing = would read back as a default.
    if (name.find('=') != name.npos) throw std::logic_error("define_string: parameter name contains =");
    parameters.push_back(default_value ? name + "=" + *default_value : name);
  }
  // TODO: avoid extra copy to vector by make format_define smarter.
  const std::vector<std::string_view> views(parameters.begin(), parameters.end());
  return pepp::bts::format_define(definition.name, views, definition.body);
}

std::expected<std::shared_ptr<pepp::tc::MacroDefinition>, std::string>
pepp::tc::asmb::detail::parse_define_string(std::string_view string) {
  const auto parsed = pepp::bts::parse_define(string);
  if (!parsed) return std::unexpected("unterminated parameter list in define string");
  // define_string always writes a parameter list.
  else if (!parsed->parameters) return std::unexpected("define string has no parameter list");
  auto ret = std::make_shared<MacroDefinition>();
  ret->name = parsed->name;
  for (const auto &parameter : *parsed->parameters) {
    const auto equals = parameter.find('=');
    if (equals == parameter.npos) ret->parameters.push_back({.name = std::string(parameter)});
    else
      ret->parameters.push_back({.name = std::string(parameter.substr(0, equals)),
                                 .default_value = std::string(parameter.substr(equals + 1))});
  }
  ret->body = parsed->definition;
  return ret;
}

std::expected<std::shared_ptr<pepp::tc::MacroTable>, std::string>
pepp::tc::asmb::read_macro_table(const pepp::bts::AnyInputElf &elf, std::shared_ptr<const MacroTable> parent) {
  const auto macros = std::visit([](const auto &file) { return read_macros(*file); }, elf);
  if (!macros) return std::unexpected(macros.error());
  auto ret = std::make_shared<MacroTable>(std::move(parent));
  for (const auto &macro : *macros) ret->insert(macro.definition, MacroTable::SearchMode::Local);
  return ret;
}
