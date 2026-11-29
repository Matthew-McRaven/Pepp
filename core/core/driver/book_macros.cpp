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

#include "core/driver/book_macros.hpp"
#include <memory>
#include <regex>
#include <string>

void pepp::tc::add_book_macros(const pepp::Book &book, pepp::Architecture arch, MacroRegistry &registry) {
  static const std::regex positional(R"(\$([0-9]+))");
  for (const auto &file : book.macros()) {
    if (file->arch != arch) continue;
    auto definition = std::make_shared<MacroDefinition>();
    definition->name = file->name.starts_with("@") ? file->name : "@" + file->name;
    for (int it = 1; it <= file->argcount; it++) definition->arguments.push_back({.name = "arg" + std::to_string(it)});
    definition->body = std::regex_replace(file->body, positional, R"(\arg$1)");
    registry.insert(definition);
  }
}
