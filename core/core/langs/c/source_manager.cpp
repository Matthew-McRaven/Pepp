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
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/source_manager.hpp"
#include "core/langs/c/source_site.hpp"

namespace pepp::tc::c {

SourceSite::SourceSite(const Token &tok) : location(tok.location), expansion(tok.expansion) {}

void SourceManager::clear() {
  _lines.clear();
  _expansions.clear();
}

void SourceManager::add_line_directive(support::SourceFileID file, u32 first_line, i64 delta,
                                       support::SourceFileID presumed_file) {
  _lines.add(file, first_line, delta, presumed_file);
}

ExpansionID SourceManager::add_expansion(const Expansion &expansion) { return _expansions.add(expansion); }
const Expansion &SourceManager::expansion(ExpansionID id) const { return _expansions.at(id); }
ExpansionID SourceManager::root_expansion(ExpansionID id) const { return _expansions.root(id); }
support::SourceLocation SourceManager::expansion_location(const Token &tok) const {
  if (!tok.expansion) return tok.location;
  return std::get<MacroExpansion>(_expansions.at(_expansions.root(tok.expansion))).call_site;
}

support::PresumedLocation SourceManager::presumed_location(const Token &tok) const {
  return presumed_location(expansion_location(tok));
}

support::PresumedLocation SourceManager::presumed_location(const support::SourceLocation &location) const {
  return _lines.presumed_location(location.file, location.physical_line());
}

u32 SourceManager::presumed_line(const Token &tok) const { return presumed_location(tok).line; }

support::SourceFileID SourceManager::presumed_file(const Token &tok) const { return presumed_location(tok).file; }

} // namespace pepp::tc::c
