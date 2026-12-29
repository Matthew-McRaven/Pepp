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

;If both high words are 0, leave them 0, since __muldi3 stores them once for four calls.
;Only the low 16 bits of a high word times a low word reach the result, so __mulhi3 is wide enough.
         .EXPORT __mulsi3
__mulsi3:LDWA    2,s
         BREQ    .Lcross
         SUBSP   2,i
         LDWX    10,s
         STWX    0,s
         CALL    __mulhi3
         ADDSP   2,i
         STWA    2,s
.Lcross: LDWA    6,s
         BREQ    .Llow
         SUBSP   2,i
         LDWX    6,s
         STWX    0,s
         CALL    __mulhi3
         ADDSP   2,i
         ADDA    2,s
         STWA    2,s
.Llow:   LDWA    4,s
         LDWX    8,s
         CPWA    8,s
         BRC     .Lorder
         STWX    4,s
         STWA    8,s
         LDWX    8,s
;X holds the remaining multiplier bits above the high word of the product, which must start at 0.
.Lorder: LDWA    0,i
         CPWX    256,i
         BRC     .Lstep1
         LDWX    9,s
         ANDX    0xFF00,i
         BR      .Lstep9
.Lstep1: ASLA
         ROLX
         BRC     .Ladd1
.Lstep2: ASLA
         ROLX
         BRC     .Ladd2
.Lstep3: ASLA
         ROLX
         BRC     .Ladd3
.Lstep4: ASLA
         ROLX
         BRC     .Ladd4
.Lstep5: ASLA
         ROLX
         BRC     .Ladd5
.Lstep6: ASLA
         ROLX
         BRC     .Ladd6
.Lstep7: ASLA
         ROLX
         BRC     .Ladd7
.Lstep8: ASLA
         ROLX
         BRC     .Ladd8
.Lstep9: ASLA
         ROLX
         BRC     .Ladd9
.Lstep10:ASLA
         ROLX
         BRC     .Ladd10
.Lstep11:ASLA
         ROLX
         BRC     .Ladd11
.Lstep12:ASLA
         ROLX
         BRC     .Ladd12
.Lstep13:ASLA
         ROLX
         BRC     .Ladd13
.Lstep14:ASLA
         ROLX
         BRC     .Ladd14
.Lstep15:ASLA
         ROLX
         BRC     .Ladd15
.Lstep16:ASLA
         ROLX
         BRC     .Ladd16
.Lstep17:ADDX    2,s
         RET
;A is 0 here, so the addition cannot carry.
.Ladd1:  ADDA    4,s
         BR      .Lstep2
.Ladd2:  ADDA    4,s
         BRC     .Lcar2
         BR      .Lstep3
.Lcar2:  ADDX    1,i
         BR      .Lstep3
.Ladd3:  ADDA    4,s
         BRC     .Lcar3
         BR      .Lstep4
.Lcar3:  ADDX    1,i
         BR      .Lstep4
.Ladd4:  ADDA    4,s
         BRC     .Lcar4
         BR      .Lstep5
.Lcar4:  ADDX    1,i
         BR      .Lstep5
.Ladd5:  ADDA    4,s
         BRC     .Lcar5
         BR      .Lstep6
.Lcar5:  ADDX    1,i
         BR      .Lstep6
.Ladd6:  ADDA    4,s
         BRC     .Lcar6
         BR      .Lstep7
.Lcar6:  ADDX    1,i
         BR      .Lstep7
.Ladd7:  ADDA    4,s
         BRC     .Lcar7
         BR      .Lstep8
.Lcar7:  ADDX    1,i
         BR      .Lstep8
.Ladd8:  ADDA    4,s
         BRC     .Lcar8
         BR      .Lstep9
.Lcar8:  ADDX    1,i
         BR      .Lstep9
.Ladd9:  ADDA    4,s
         BRC     .Lcar9
         BR      .Lstep10
.Lcar9:  ADDX    1,i
         BR      .Lstep10
.Ladd10: ADDA    4,s
         BRC     .Lcar10
         BR      .Lstep11
.Lcar10: ADDX    1,i
         BR      .Lstep11
.Ladd11: ADDA    4,s
         BRC     .Lcar11
         BR      .Lstep12
.Lcar11: ADDX    1,i
         BR      .Lstep12
.Ladd12: ADDA    4,s
         BRC     .Lcar12
         BR      .Lstep13
.Lcar12: ADDX    1,i
         BR      .Lstep13
.Ladd13: ADDA    4,s
         BRC     .Lcar13
         BR      .Lstep14
.Lcar13: ADDX    1,i
         BR      .Lstep14
.Ladd14: ADDA    4,s
         BRC     .Lcar14
         BR      .Lstep15
.Lcar14: ADDX    1,i
         BR      .Lstep15
.Ladd15: ADDA    4,s
         BRC     .Lcar15
         BR      .Lstep16
.Lcar15: ADDX    1,i
         BR      .Lstep16
.Ladd16: ADDA    4,s
         BRC     .Lcar16
         BR      .Lstep17
.Lcar16: ADDX    1,i
         BR      .Lstep17
         .SIZE   __mulsi3, .-__mulsi3
