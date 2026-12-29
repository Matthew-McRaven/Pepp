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
         .EXPORT __divhi3
__divhi3:LDWX    2,s
         BRLT    .Lnegate
         CPWA    0,i
         BRGE    .Lsame
         NEGA
;The operands have different signs, so negate the quotient of their magnitudes.
.Ldiffer:CALL    __udivmodhi4
         NEGX
         STWX    2,s
         LDWA    2,s
         RET
.Lnegate:NEGX
         STWX    2,s
         CPWA    0,i
         BRGE    .Ldiffer
         NEGA
.Lsame:  CALL    __udivmodhi4
         STWX    2,s
         LDWA    2,s
         RET
         .SIZE   __divhi3, .-__divhi3
