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

;The quotient truncates toward zero.
         .EXPORT __divsi3
__divsi3:LDWX    6,s
         BRLT    .Lnegate
         LDWX    2,s
         BRLT    .Lfirst
.Lsame:  CALL    __udivmodsi4
         LDWA    4,s
         LDWX    2,s
         RET
;A 32-bit negation inverts the high word, and adds 1 to it only if the low word is 0.
.Lnegate:NOTX
         LDWA    8,s
         NEGA
         STWA    8,s
         BRNE    .Lsecond
         ADDX    1,i
.Lsecond:STWX    6,s
         LDWX    2,s
         BRGE    .Ldiffer
         NOTX
         LDWA    4,s
         NEGA
         STWA    4,s
         BRNE    .Lboth
         ADDX    1,i
.Lboth:  STWX    2,s
         BR      .Lsame
.Lfirst: NOTX
         LDWA    4,s
         NEGA
         STWA    4,s
         BRNE    .Lstore
         ADDX    1,i
.Lstore: STWX    2,s
;The operands have different signs, so negate the quotient of their magnitudes.
.Ldiffer:CALL    __udivmodsi4
         LDWX    2,s
         NOTX
         LDWA    4,s
         NEGA
         BRNE    .Lret
         ADDX    1,i
.Lret:   RET
         .SIZE   __divsi3, .-__divsi3
