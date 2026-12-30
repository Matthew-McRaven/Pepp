# Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
#
# This file is part of Pepp.
#
# Pepp is free software; you can redistribute it and/or modify it under
# the terms of the GNU General Public License as published by the Free
# Software Foundation; either version 3, or (at your option) any later
# version.
#
# Pepp is distributed in the hope that it will be useful, but WITHOUT ANY
# WARRANTY; without even the implied warranty of MERCHANTABILITY or
# FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
# for more details.
#
# Under Section 7 of GPL version 3, you are granted additional
# permissions described in the GCC Runtime Library Exception, version
# 3.1, as published by the Free Software Foundation.
#
# You should have received a copy of the GNU General Public License and
# a copy of the GCC Runtime Library Exception along with this program;
# see the files LICENSE and COPYING.RUNTIME respectively.  If not, see
# <https://www.gnu.org/licenses/>.

        .text
        .globl  _start
        .globl  _exit
# At process entry, the kernel leaves sp aligned to 16 bytes and pointing to argc, followed by argv.
_start: lw      a0, 0(sp)
        addi    a1, sp, 4
        call    main
# Fall through to _exit, which takes the result of main in a0.
        .size   _start, . - _start
_exit:  li      a7, 94          # exit_group
        ecall
        .size   _exit, . - _exit
        .globl  _write
_write: li      a7, 64          # write
        ecall
        ret
        .size   _write, . - _write
