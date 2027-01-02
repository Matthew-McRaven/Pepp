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

;Writes the product to the address at 2,s. The operands are at 4,s and 12,s, each with its highest word first. After
;SUBSP, 0,s to 7,s hold the arguments of __mulsi3, and the operands are at 12,s and 20,s. Build the product over the
;operands, with the high half at 12,s and the low half at 20,s.
         .EXPORT __muldi3
__muldi3:SUBSP 8,i
;Only the low 32 bits of a high half times a low half reach the result, so __mulsi3 is wide enough.
         LDWA    12,s
         ORA     14,s
         BREQ    .Lsecond
         LDWA    12,s
         STWA    0,s
         LDWA    14,s
         STWA    2,s
         LDWA    24,s
         STWA    4,s
         LDWA    26,s
         STWA    6,s
         CALL    __mulsi3
         STWA    14,s
         STWX    12,s
.Lsecond:LDWA    20,s
         ORA     22,s
         BREQ    .Llow
         LDWA    16,s
         STWA    0,s
         LDWA    18,s
         STWA    2,s
         LDWA    20,s
         STWA    4,s
         LDWA    22,s
         STWA    6,s
         CALL    __mulsi3
         ADDA    14,s
         STWA    14,s
         BRC     .Lcarry1
         BR      .Lhigh1
.Lcarry1:ADDX    1,i
.Lhigh1: ADDX    12,s
         STWX    12,s
;With both high words 0, __mulsi3 returns the whole product of two words and leaves those high words 0. It may swap the
;low words, so store both before each call.
.Llow:   LDWA    0,i
         STWA    0,s
         STWA    4,s
         LDWA    18,s
         STWA    2,s
         LDWA    26,s
         STWA    6,s
         CALL    __mulsi3
         STWA    22,s
         STWX    20,s
.Lcross1:LDWA    24,s
         BREQ    .Lcross2
         STWA    2,s
         LDWA    18,s
         STWA    6,s
         CALL    __mulsi3
         ADDA    20,s
         STWA    20,s
         BRC     .Lc1
         BR      .Ln1
;The high word of a product of two words is at most 0xFFFE, so ADDX 1,i cannot carry here or in .Lc2.
.Lc1:    ADDX    1,i
.Ln1:    ADDX    14,s
         STWX    14,s
         BRC     .Li1
         BR      .Lcross2
.Li1:    LDWA    12,s
         ADDA    1,i
         STWA    12,s
.Lcross2:LDWA    16,s
         BREQ    .Lstore
         STWA    2,s
         LDWA    26,s
         STWA    6,s
         CALL    __mulsi3
         ADDA    20,s
         STWA    20,s
         BRC     .Lc2
         BR      .Ln2
.Lc2:    ADDX    1,i
.Ln2:    ADDX    14,s
         STWX    14,s
         BRC     .Li2
         BR      .Ltop
.Li2:    LDWA    12,s
         ADDA    1,i
         STWA    12,s
.Ltop:   LDWA    24,s
         BREQ    .Lstore
         STWA    6,s
         LDWA    16,s
         STWA    2,s
         CALL    __mulsi3
         ADDA    14,s
         STWA    14,s
         BRC     .Lcarry2
         BR      .Lhigh2
.Lcarry2:ADDX    1,i
.Lhigh2: ADDX    12,s
         STWX    12,s
.Lstore: LDWX    10,s
         LDWA    12,s
         STWA    0,x
         LDWA    14,s
         STWA    2,x
         LDWA    20,s
         STWA    4,x
         LDWA    22,s
         STWA    6,x
         ADDSP   8,i
         RET
         .SIZE   __muldi3, .-__muldi3
