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
#include "core/compile/backend/pep10/peephole.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "optimize.hpp"

using pepp::tc::backend::pep10::run_peephole;

TEST_CASE("Pep/10 peephole combines adjacent stack adjustments",
          "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  // NOTA keeps the pairs apart.
  CHECK(optimize(run_peephole, R"(         SUBSP   2,i
         SUBSP   4,i
         NOTA
         ADDSP   6,i
         SUBSP   2,i
         NOTA
         ADDSP   2,i
         SUBSP   6,i
         NOTA
         ADDSP   4,i
         SUBSP   4,i
         NOTA
         ADDSP   size,i
         ADDSP   2,i
size:    .EQUATE 2)") == R"(         SUBSP   6,i
         NOTA
         ADDSP   4,i
         NOTA
         SUBSP   4,i
         NOTA
         NOTA
         ADDSP   size,i
         ADDSP   2,i
size:    .EQUATE 2)");
  const std::string_view source = R"(         SUBSP   2,i
         SUBSP   4,i)";
  // The second SUBSP is volatile, so the pair stays.
  CHECK(optimize(run_peephole, source, 1) == source);
}

TEST_CASE("Pep/10 peephole removes and follows branches, and replaces a BR to a RET",
          "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  // Data separates BR c from its target, no RET is conditional, no line declares far, and BR loop leads to itself.
  CHECK(optimize(run_peephole, R"(         BREQ    a,i
a:
b:
         NOTA
         BR      c,i
         .WORD   5
c:
         NOTA
         BRNE    done,i
         BR      done,i
         NOTA
done:
         RET
         BR      far,i
         BRLT    hop,i
         BR      hop,i
         BRGE    back,i
fwd:
         NOTA
back:
         BR      fwd,i
hop:
         BR      done,i
loop:
         BR      loop,i)") == R"(a:
b:
         NOTA
         BR      c
         .WORD   5
c:
         NOTA
         BRNE    done
         RET
         NOTA
done:
         RET
         BR      far
         BRLT    done
         RET
fwd:
         NOTA
back:
         BR      fwd
hop:
         RET
loop:
         BR      loop)");
}

TEST_CASE("Pep/10 peephole removes a redundant compare with 0",
          "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  // A compare stays if BRC reads its C, its operand is 1, or the line above leaves A unchanged.
  CHECK(optimize(run_peephole, R"(         ADDA    1,i
         CPWA    0,i
         BREQ    done,i
         LDWA    0,s
         CPWA    0,i
         BRC     done,i
         LDWX    2,i
         CPWX    0x0,i
         LDWA    0,s
         CPWA    1,i
         CPWA    0,i
         LDWX    0,s
         CPWA    0,i
done:
         CPWA    1,i)") == R"(         ADDA    1,i
         BREQ    done
         LDWA    0,s
         CPWA    0,i
         BRC     done
         LDWX    2,i
         LDWA    0,s
         CPWA    1,i
         CPWA    0,i
         LDWX    0,s
         CPWA    0,i
done:
         CPWA    1,i)");
}

TEST_CASE("Pep/10 peephole folds an addition to X into an indexed access",
          "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  // A pair stays if STWX stores the sum, BREQ reads the Z of ADDX, or the access has a nonzero operand.
  CHECK(optimize(run_peephole, R"(         ADDX    arr,i
         LDWX    0,x
         ADDX    2,s
         STWA    0,x
         LDWX    1,i
         ADDX    4,i
         LDWA    2,x
         LDWX    1,i
         ADDX    6,i
         LDWA    0,x
         STWX    0,s
         ADDX    8,i
         STBA    0,x
         BREQ    done,i
         NOTA
done:
         LDWX    1,i
         CPWA    1,i)") == R"(         LDWX    arr,x
         STWA    2,sfx
         LDWX    1,i
         ADDX    4,i
         LDWA    2,x
         LDWX    1,i
         ADDX    6,i
         LDWA    0,x
         STWX    0,s
         ADDX    8,i
         STBA    0,x
         BREQ    done
         NOTA
done:
         LDWX    1,i
         CPWA    1,i)");
}
