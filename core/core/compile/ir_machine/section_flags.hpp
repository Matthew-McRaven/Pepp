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

#include <string>

namespace pepp::tc {
struct SectionFlags {
  bool r = false, w = false, x = false, z = false;
  // False for a section that occupies no memory (e.g., .comment).
  bool alloc = true;
  bool operator==(const SectionFlags &) const = default;
  // Omits alloc, which .SECTION in Pep programs cannot express.
  std::string to_string() const;
};
} // namespace pepp::tc
