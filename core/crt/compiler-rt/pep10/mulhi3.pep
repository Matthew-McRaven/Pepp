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

;Signed and unsigned multiplication agree in the low 16 bits of the product. The smaller operand is the multiplier.
         .EXPORT __mulhi3
__mulhi3:CPWA    2,s
         BRC     .Lsecond
         SUBSP   2,i
         STWA    0,s
         CPWA    16,i
         BRC     .Lbig
         LDWX    0,s
         ADDSP   2,i
         LDWA    2,s
         ASLX
         BR      .Ltable,x
.Lbig:   CPWA    256,i
         BRC     .Lword
         LDWX    1,s
         ADDSP   2,i
         BR      .Lbyte
.Lword:  LDWX    0,s
         ADDSP   2,i
         CPWX    0x8001,i
         BRC     .Lnegate
         BR      .Lbits
.Lsecond:LDWX    2,s
         CPWX    16,i
         BRC     .Lbig2
         STWA    2,s
         ASLX
         BR      .Ltable,x
.Lbig2:  CPWX    256,i
         BRC     .Lword2
         LDWX    3,s
         STWA    2,s
;The multiplier is in the high byte of X. Steps 9 to 16 never test the low byte, which holds an unrelated value.
.Lbyte:  NOTX
         LDWA    0,i
         BR      .Lstep9
;Both operands exceed 0x8000. Their negations have the same product and are smaller than 0x8000.
.Lnegate:NEGX
         LDWA    2,s
         NEGA
         STWX    2,s
         BR      __mulhi3
.Lword2: STWA    2,s
         CPWX    0x8001,i
         BRC     .Lnegate
;Invert the multiplier, so that BRC skips the addition wherever the original bit is 0.
.Lbits:  NOTX
         LDWA    0,i
.Lstep1: ASLA
         ASLX
         BRC     .Lstep2
         ADDA    2,s
.Lstep2: ASLA
         ASLX
         BRC     .Lstep3
         ADDA    2,s
.Lstep3: ASLA
         ASLX
         BRC     .Lstep4
         ADDA    2,s
.Lstep4: ASLA
         ASLX
         BRC     .Lstep5
         ADDA    2,s
.Lstep5: ASLA
         ASLX
         BRC     .Lstep6
         ADDA    2,s
.Lstep6: ASLA
         ASLX
         BRC     .Lstep7
         ADDA    2,s
.Lstep7: ASLA
         ASLX
         BRC     .Lstep8
         ADDA    2,s
.Lstep8: ASLA
         ASLX
         BRC     .Lstep9
         ADDA    2,s
.Lstep9: ASLA
         ASLX
         BRC     .Lstep10
         ADDA    2,s
.Lstep10:ASLA
         ASLX
         BRC     .Lstep11
         ADDA    2,s
.Lstep11:ASLA
         ASLX
         BRC     .Lstep12
         ADDA    2,s
.Lstep12:ASLA
         ASLX
         BRC     .Lstep13
         ADDA    2,s
.Lstep13:ASLA
         ASLX
         BRC     .Lstep14
         ADDA    2,s
.Lstep14:ASLA
         ASLX
         BRC     .Lstep15
         ADDA    2,s
.Lstep15:ASLA
         ASLX
         BRC     .Lstep16
         ADDA    2,s
.Lstep16:ASLA
         ASLX
         BRC     .Lstep17
         ADDA    2,s
.Lstep17:RET
.Lx0:    LDWA    0,i
         RET
.Lx1:    RET
.Lx2:    ASLA
         RET
.Lx3:    ASLA
         ADDA    2,s
         RET
.Lx4:    ASLA
         ASLA
         RET
.Lx5:    ASLA
         ASLA
         ADDA    2,s
         RET
.Lx6:    ASLA
         ADDA    2,s
         ASLA
         RET
.Lx7:    ASLA
         ADDA    2,s
         ASLA
         ADDA    2,s
         RET
.Lx8:    ASLA
         ASLA
         ASLA
         RET
.Lx9:    ASLA
         ASLA
         ASLA
         ADDA    2,s
         RET
.Lx10:   ASLA
         ASLA
         ADDA    2,s
         ASLA
         RET
.Lx11:   ASLA
         ASLA
         ADDA    2,s
         ASLA
         ADDA    2,s
         RET
.Lx12:   ASLA
         ADDA    2,s
         ASLA
         ASLA
         RET
.Lx13:   ASLA
         ADDA    2,s
         ASLA
         ASLA
         ADDA    2,s
         RET
.Lx14:   ASLA
         ADDA    2,s
         ASLA
         ADDA    2,s
         ASLA
         RET
.Lx15:   ASLA
         ADDA    2,s
         ASLA
         ADDA    2,s
         ASLA
         ADDA    2,s
         RET
.Ltable: .WORD   .Lx0
         .WORD   .Lx1
         .WORD   .Lx2
         .WORD   .Lx3
         .WORD   .Lx4
         .WORD   .Lx5
         .WORD   .Lx6
         .WORD   .Lx7
         .WORD   .Lx8
         .WORD   .Lx9
         .WORD   .Lx10
         .WORD   .Lx11
         .WORD   .Lx12
         .WORD   .Lx13
         .WORD   .Lx14
         .WORD   .Lx15
         .SIZE   __mulhi3, .-__mulhi3
