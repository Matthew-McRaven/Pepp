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
#include "core/langs/c/source_manager.hpp"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {

void SourceManager::clear() {
  _lines.clear();
  _expansions.clear();
}

void SourceManager::add_line_directive(support::SourceFileID file, u32 first_line, i64 delta,
                                       support::SourceFileID display_file) {
  _lines.add(file, first_line, delta, display_file);
}

ExpansionID SourceManager::add_expansion(const Expansion &expansion) { return _expansions.add(expansion); }
const Expansion &SourceManager::expansion(ExpansionID id) const { return _expansions.at(id); }
ExpansionID SourceManager::root_expansion(ExpansionID id) const { return _expansions.root(id); }
support::SourceLocation SourceManager::root_location(const Token &tok) const {
  return tok.expansion.valid() ? _expansions.at(_expansions.root(tok.expansion)).call_site : tok.location;
}

u32 SourceManager::root_line(const Token &tok) const {
  return tok.expansion.valid() ? _expansions.at(_expansions.root(tok.expansion)).line : tok.line;
}

u32 SourceManager::line_of(const Token &tok) const { return _lines.line_of(root_location(tok).file, root_line(tok)); }

support::SourceFileID SourceManager::file_of(const Token &tok) const {
  return _lines.file_of(root_location(tok).file, root_line(tok));
}

} // namespace pepp::tc::c
