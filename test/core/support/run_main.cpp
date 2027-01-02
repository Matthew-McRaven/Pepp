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

#include "run_main.hpp"

TEST_CASE("Pep/10 run_main", "[scope:core][scope:core.compile][scope:core.compile.backend][kind:int][arch:pep10]") {
  // add() takes 0x1234 and 0x5A79 on the stack, and returns their sum in A and their difference in X.
  const RunResult result = run_main(R"(
main:    SUBSP   4,i
         LDWA    0x1234,i
         STWA    0,s
         LDWA    0x5A79,i
         STWA    2,s
         CALL    add
         ADDSP   4,i
         RET
add:     LDWX    4,s
         SUBX    2,s
         LDWA    2,s
         ADDA    4,s
         RET
)");
  CHECK(result.a == 0x6CAD);
  CHECK(result.x == 0x4845);
}
