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

;The core of the 16-bit division functions. C code must not call it, since its arguments differ from those in int_lib.h.
;Divides A by the word at 4,s, the second argument of the calling function. Returns the remainder in A and the quotient
;in X. Division by zero returns a quotient of 0 and the dividend as the remainder.
         .EXPORT __udivmodhi4
__udivmodhi4:CPWA 4,s
         BRC     .Ldivide
         LDWX    0,i
         RET
.Ldivide:LDWX    4,s
         BREQ    .Lreturn
         CPWX    0x4001,i
         BRC     .Lsubtract
         CPWX    256,i
         BRC     .Lbyte
         CPWA    256,i
         BRC     .Lword
;The quotient fits in 8 bits, so the high byte of the dividend starts as the remainder. Its low byte starts in the high
;byte of X, where each step makes room for one quotient bit.
.Lbyte:  SUBSP   2,i
         STWA    0,s
         LDWX    1,s
         LDBA    0,s
         ADDSP   2,i
         CALL    .Lsteps
         CALL    .Lsteps
         ROLX
         ANDX    0x00FF,i
.Lreturn:RET
;The quotient may need 16 bits, so the remainder starts at 0.
.Lword:  SUBSP   2,i
         STWA    0,s
         LDWX    0,s
         LDWA    0,i
         ADDSP   2,i
         CALL    .Lsteps
         CALL    .Lsteps
         CALL    .Lsteps
         CALL    .Lsteps
         ROLX
         RET
;The quotient is at most 3. With a divisor above 0x4000, .Lsteps could shift the remainder past 0x7FFF, the limit of its
;signed comparison.
.Lsubtract:LDWX  0,i
.Lagain: SUBA    4,s
         ADDX    1,i
         CPWA    4,s
         BRC     .Lagain
         RET
;Four steps of long division. Each shifts the previous quotient bit from C into X, and the next dividend bit from X into
;A. The new quotient bit ends in C, from CPWA if the branch skips the subtraction, and otherwise from SUBA.
.Lsteps: ROLX
         ROLA
         CPWA    6,s
         BRLT    .Lstep2
         SUBA    6,s
.Lstep2: ROLX
         ROLA
         CPWA    6,s
         BRLT    .Lstep3
         SUBA    6,s
.Lstep3: ROLX
         ROLA
         CPWA    6,s
         BRLT    .Lstep4
         SUBA    6,s
.Lstep4: ROLX
         ROLA
         CPWA    6,s
         BRLT    .Ldone
         SUBA    6,s
.Ldone:  RET
         .SIZE   __udivmodhi4, .-__udivmodhi4
