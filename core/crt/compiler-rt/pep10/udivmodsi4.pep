; Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
;
; This file is part of Pepp.
;
; Pepp is free software; you can redistribute it and/or modify it under
; the terms of the GNU General Public License as published by the Free
; Software Foundation; either version 3, or (at your option) any later
; version.
;
; Pepp is distributed in the hope that it will be useful, but WITHOUT ANY
; WARRANTY; without even the implied warranty of MERCHANTABILITY or
; FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
; for more details.
;
; Under Section 7 of GPL version 3, you are granted additional
; permissions described in the GCC Runtime Library Exception, version
; 3.1, as published by the Free Software Foundation.
;
; You should have received a copy of the GNU General Public License and
; a copy of the GCC Runtime Library Exception along with this program;
; see the files LICENSE and COPYING.RUNTIME respectively.  If not, see
; <https://www.gnu.org/licenses/>.

;The core of the 32-bit division functions. C code must not call it, since its arguments differ from those in int_lib.h.
;Divides the first argument of the calling function by its second, and replaces the first by the quotient. Returns the
;remainder's low word in A, and stores its high word over that of the second argument. Division by zero returns a
;quotient of 0 and the dividend as the remainder.
         .EXPORT __udivmodsi4
__udivmodsi4:LDWA 8,s
         BRNE    .Lwide
         LDWA    4,s
         BREQ    .Lnarrow
         CPWA    10,s
         BRC     .Lhigh
         LDWX    0,i
;A is the remainder, and X the quotient, of dividing the dividend's high word by the divisor.
.Llow:   STWX    4,s
         LDWX    10,s
         CPWX    0x4001,i
         LDWX    6,s
         BRC     .Llarge
         CALL    .Lsteps
         CALL    .Lsteps
         CALL    .Lsteps
         CALL    .Lsteps
         ROLX
.Ldone:  STWX    6,s
         RET
.Llarge: CALL    .Lcarry
         CALL    .Lcarry
         CALL    .Lcarry
         CALL    .Lcarry
         BR      .Ldone
.Lhigh:  LDWX    10,s
         BREQ    .Lzero
         SUBSP   4,i
         STWX    2,s
         CALL    __udivmodhi4
         ADDSP   4,i
         BR      .Llow
.Lnarrow:LDWA    6,s
         LDWX    10,s
         SUBSP   4,i
         STWX    2,s
         CALL    __udivmodhi4
         ADDSP   4,i
         BR      .Ldone
.Lzero:  STWA    8,s
         LDWA    6,s
         STWX    4,s
         BR      .Ldone
;Four steps of long division, as in udivmodhi4.pep, for a divisor of at most 0x4000.
.Lsteps: ROLX
         ROLA
         CPWA    12,s
         BRLT    .Lstep2
         SUBA    12,s
.Lstep2: ROLX
         ROLA
         CPWA    12,s
         BRLT    .Lstep3
         SUBA    12,s
.Lstep3: ROLX
         ROLA
         CPWA    12,s
         BRLT    .Lstep4
         SUBA    12,s
.Lstep4: ROLX
         ROLA
         CPWA    12,s
         BRLT    .Lret
         SUBA    12,s
.Lret:   RET
;Four steps of long division for any 16-bit divisor. If ROLA sets C, the remainder exceeds the divisor.
.Lcarry: ASLX
         ROLA
         BRC     .Lsub1
         CPWA    12,s
         BRC     .Lsub1
.Lcarry2:ASLX
         ROLA
         BRC     .Lsub2
         CPWA    12,s
         BRC     .Lsub2
.Lcarry3:ASLX
         ROLA
         BRC     .Lsub3
         CPWA    12,s
         BRC     .Lsub3
.Lcarry4:ASLX
         ROLA
         BRC     .Lsub4
         CPWA    12,s
         BRC     .Lsub4
         RET
.Lsub1:  SUBA    12,s
         ADDX    1,i
         BR      .Lcarry2
.Lsub2:  SUBA    12,s
         ADDX    1,i
         BR      .Lcarry3
.Lsub3:  SUBA    12,s
         ADDX    1,i
         BR      .Lcarry4
.Lsub4:  SUBA    12,s
         ADDX    1,i
         RET
;A two-word divisor limits the quotient to one word, built at 2,s. 0,s is the bit for the divisor's current shift.
.Lwide:  SUBSP   4,i
         LDWA    0,i
         STWA    2,s
         LDWA    1,i
         STWA    0,s
;Shift the divisor left. After the loop, twice the divisor exceeds the dividend.
.Lalign: LDWA    12,s
         BRLT    .Lcmp
         CPWA    8,s
         BRC     .Lcmp
         LDWX    14,s
         ASLX
         STWX    14,s
         ROLA
         STWA    12,s
         LDWX    0,s
         ASLX
         STWX    0,s
         BR      .Lalign
.Lcmp:   LDWX    10,s
         LDWA    8,s
         CPWA    12,s
         BREQ    .Lequal
         BRC     .Lsub
         BR      .Lshift
.Lequal: CPWX    14,s
         BRC     .Lsub
         BR      .Lshift
.Lsub:   SUBX    14,s
         BRC     .Lborrow
         SUBA    1,i
.Lborrow:SUBA    12,s
         STWX    10,s
         STWA    8,s
         LDWA    2,s
         ADDA    0,s
         STWA    2,s
;ANDA after ASRA makes the shift logical and preserves C for RORA.
.Lshift: LDWA    12,s
         ASRA
         ANDA    0x7FFF,i
         STWA    12,s
         LDWA    14,s
         RORA
         STWA    14,s
         LDWA    0,s
         ASRA
         ANDA    0x7FFF,i
         STWA    0,s
         BRNE    .Lcmp
         LDWA    8,s
         STWA    12,s
         LDWA    10,s
         LDWX    0,i
         STWX    8,s
         LDWX    2,s
         ADDSP   4,i
         BR      .Ldone
         .SIZE   __udivmodsi4, .-__udivmodsi4
