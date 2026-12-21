/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * As a special exception, if you link this library with other files to
 * produce an executable, this library does not by itself cause the
 * resulting executable to be covered by the GNU General Public License.
 * This exception does not invalidate any other reason why the executable
 * file might be covered by the GNU General Public License.
 */
#pragma once

// The unsigned division routines return the remainder of num / den if the last argument is nonzero, otherwise the
// quotient. Their signature and structure follow libgcc's __udivmodsi4.
unsigned __udivmodhi4(unsigned num, unsigned den, int modwanted);
unsigned long __udivmodsi4(unsigned long num, unsigned long den, int modwanted);
unsigned long long __udivmoddi4(unsigned long long num, unsigned long long den, int modwanted);
