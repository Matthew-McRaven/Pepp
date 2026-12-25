/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This file is part of Pepp.
 *
 * Pepp is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 3, or (at your option) any later
 * version.
 *
 * Pepp is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * for more details.
 *
 * Under Section 7 of GPL version 3, you are granted additional
 * permissions described in the GCC Runtime Library Exception, version
 * 3.1, as published by the Free Software Foundation.
 *
 * You should have received a copy of the GNU General Public License and
 * a copy of the GCC Runtime Library Exception along with this program;
 * see the files LICENSE and COPYING.RUNTIME respectively.  If not, see
 * <https://www.gnu.org/licenses/>.
 */
#pragma once

// The unsigned division routines return the remainder of num / den if the last argument is nonzero, otherwise the
// quotient. Their signature follows libgcc's __udivmodsi4.
unsigned __udivmodhi4(unsigned num, unsigned den, int modwanted);
unsigned long __udivmodsi4(unsigned long num, unsigned long den, int modwanted);
unsigned long long __udivmoddi4(unsigned long long num, unsigned long long den, int modwanted);

int __mulhi3(int a, int b);
