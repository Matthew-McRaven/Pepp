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
#include "core/compile/backend/pep10/redundant_loads.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "optimize.hpp"

using pepp::tc::backend::pep10::remove_redundant_loads;

TEST_CASE("Pep/10 redundant load removal tracks the values held by A and X",
          "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  // A load stays if its value may have changed, BREQ reads its Z, or it is volatile.
  const std::string_view source = R"(slot:    .EQUATE 2
         STWA    slot,s
         LDWA    slot,s
         SUBSP   4,i
         LDWA    6,s
         ADDSP   4,i
         STWA    count,d
         LDWA    slot,s
         LDWX    5,i
         STWX    0,sf
         LDWX    5,i
         LDWA    slot,s
         STBA    3,s
         LDWA    slot,s
         STWX    1,s
         LDWA    slot,s
         LDWX    6,i
         LDWX    5,i
         LDWA    slot,s
         BREQ    done
         LDWX    5,i
         CALL    f
         LDWX    5,i
done:
         LDWX    5,i
         LDWX    5,i
         RET)";
  CHECK(optimize(remove_redundant_loads, source, 25) == R"(slot:    .EQUATE 2
         STWA    slot,s
         SUBSP   4,i
         ADDSP   4,i
         STWA    count,d
         LDWX    5,i
         STWX    0,sf
         LDWA    slot,s
         STBA    3,s
         LDWA    slot,s
         STWX    1,s
         LDWA    slot,s
         LDWX    6,i
         LDWX    5,i
         LDWA    slot,s
         BREQ    done
         CALL    f
         LDWX    5,i
done:
         LDWX    5,i
         RET)");
}

TEST_CASE("Pep/10 redundant load removal follows the control flow",
          "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  // The loop overwrites the slot held by A. The caller also enters at top. Nothing reaches the lines after BR top.
  CHECK(optimize(remove_redundant_loads, R"(top:
         LDWX    3,i
         STWA    0,s
loop:
         LDWA    0,s
         STWX    0,s
         CPWX    0,i
         BRNE    loop
         LDWX    3,i
         LDWA    1,i
         BREQ    other
         LDWA    4,i
         LDWX    5,i
         BR      join
other:
         LDWA    4,i
join:
         LDWA    4,i
         LDWX    5,i
         LDWX    3,i
         BR      top
         LDWA    6,i
         LDWA    6,i
         RET)") == R"(top:
         LDWX    3,i
         STWA    0,s
loop:
         LDWA    0,s
         STWX    0,s
         CPWX    0,i
         BRNE    loop
         LDWA    1,i
         BREQ    other
         LDWA    4,i
         LDWX    5,i
         BR      join
other:
         LDWA    4,i
join:
         LDWX    5,i
         LDWX    3,i
         BR      top
         LDWA    6,i
         LDWA    6,i
         RET)");
}
