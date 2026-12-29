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

;Link this file first, since the OS calls address 0.
         .EXPORT _start
         .EXPORT _exit
_start:  MOVSPA
         STWA    entrySP,d
         CALL    main
;Fall through with the result of main in A, the register holding the argument of _exit.
         .SIZE   _start, .-_start
_exit:   LDWX    entrySP,d
         STWA    2,x         ;The OS's slot for the result of main, above the return address
         LDWA    entrySP,d
         MOVASP
         RET
         .SIZE   _exit, .-_exit
         .SECTION ".bss","rwz"
entrySP: .BLOCK  2
