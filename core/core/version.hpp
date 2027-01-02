/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
 */

#pragma once

namespace about {
const char *g_GIT_SHA1();
bool g_GIT_HAS_TAG();
const char *g_GIT_TAG();
const char *g_CXX_COMPILER_ID();
const char *g_CXX_COMPILER_VERSION();
const char *g_BUILD_SYSTEM_NAME();
const char *g_BUILD_SYSTEM_VERSION();
const char *g_BUILD_SYSTEM_PROCESSOR();
const char *g_BUILD_TIMESTAMP();
const char *g_BUILD_YEAR();
int g_MAJOR_VERSION();
int g_MINOR_VERSION();
int g_PATCH_VERSION();
bool g_GIT_LOCAL_CHANGES();
} // namespace about
