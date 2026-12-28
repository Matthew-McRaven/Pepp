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
#pragma once

#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/entity_attribute.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/parse/parser_state.hpp"

namespace pepp::tc::c {

// Warn if the attribute is set, unless a deprecated entity contains the use (C23 6.7.12.4p6).
void report_deprecated_use(const ParserState &parser, const Token &name, const EntityAttribute &deprecated);

// Warn if the discarded value comes from a nodiscard function or type (C23 6.7.12.2p4). A cast to void is silent.
void report_unused_result(const ParserState &parser, const Expression &expression);

} // namespace pepp::tc::c
