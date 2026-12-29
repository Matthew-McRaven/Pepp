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
         LDWA    argv,i
         SUBSP   2,i
         STWA    0,s         ;argv. _exit pops it by restoring the SP.
         LDWA    1,i         ;argc
         CALL    main
;Fall through with the result of main in A, the register holding the argument of _exit.
         .SIZE   _start, .-_start
_exit:   LDWX    entrySP,d
         STWA    2,x         ;The OS's slot for the result of main, above the return address
         LDWA    entrySP,d
         MOVASP
         RET
         .SIZE   _exit, .-_exit
;An argc of 1 needs an empty argv[0] if the program's name is unavailable (C23 5.1.2.2.1p2). A freestanding
;implementation may choose other values (5.1.2.1p1). The program may modify the string.
         .SECTION ".data","rw"
argv:    .WORD   name
         .WORD   0
name:    .BYTE   0
         .SECTION ".bss","rwz"
entrySP: .BLOCK  2
