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

;A count of 32 or more leaves only copies of the sign bit, and a negative count shifts nothing.
         .EXPORT __ashrsi3
__ashrsi3:LDWA 4,s
         LDWX    6,s
         CPWX    8,i
         BRGE    .Lbytes
         CPWX    0,i
         BRLT    .Lby0
;Shifts by the count modulo 8. A holds the low word and 2,s the high word, since the jump through .Ltable needs X.
.Lbits:  ANDX    7,i
         ASLX
         BR      .Ltable,x
.Lbytes: CPWX    16,i
         BRGE    .Lword
;LDBA zero-extends, so LDWX 2,s only sets N for BRGE, and ORA 0xFF00,i sign-extends a negative byte.
         LDBA    2,s
         LDWX    2,s
         BRGE    .Lmove8
         ORA     0xFF00,i
.Lmove8: LDWX    3,s
         STWA    2,s
         STWX    4,s
         LDWA    4,s
         LDWX    6,s
         BR      .Lbits
.Lword:  CPWX    32,i
         BRLT    .Lshort
         LDWX    31,i
         STWX    6,s
.Lshort: LDWA    2,s
         BRLT    .Lneg16
         LDWX    0,i
         BR      .Lmove16
.Lneg16: LDWX    -1,i
.Lmove16:STWX    2,s
         STWA    4,s
         LDWX    6,s
         CPWX    24,i
         BRLT    .Lbits
         LDBA    4,s
         LDWX    2,s
         BRGE    .Lcount
         ORA     0xFF00,i
.Lcount: LDWX    6,s
         BR      .Lbits
.Lstep7: ASRX
         RORA
.Lstep6: ASRX
         RORA
.Lstep5: ASRX
         RORA
.Lstep4: ASRX
         RORA
.Lstep3: ASRX
         RORA
.Lstep2: ASRX
         RORA
.Lstep1: ASRX
         RORA
         RET
.Lby1:   LDWX    2,s
         BR      .Lstep1
.Lby2:   LDWX    2,s
         BR      .Lstep2
.Lby3:   LDWX    2,s
         BR      .Lstep3
.Lby4:   LDWX    2,s
         BR      .Lstep4
.Lby5:   LDWX    2,s
         BR      .Lstep5
.Lby6:   LDWX    2,s
         BR      .Lstep6
.Lby7:   LDWX    2,s
         BR      .Lstep7
.Lby0:   LDWX    2,s
         RET
.Ltable: .WORD   .Lby0
         .WORD   .Lby1
         .WORD   .Lby2
         .WORD   .Lby3
         .WORD   .Lby4
         .WORD   .Lby5
         .WORD   .Lby6
         .WORD   .Lby7
         .SIZE   __ashrsi3, .-__ashrsi3
