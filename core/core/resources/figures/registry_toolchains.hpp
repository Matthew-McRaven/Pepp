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
 */

#pragma once
#include <memory>
#include "core/resources/figures/builtin_registry.hpp"

namespace pepp {
// Creates a registry whose generated fragments come from the new toolchain. Figures whose OS has no linker script
// (os:pep9os, os:pep10os, os:pep10baremetal) build against its replacement (os:nu, os:nuos, os:nubm), since pas still
// assembles against the originals.
std::shared_ptr<BuiltinRegistry> registry_with_toolchains(std::unique_ptr<BuiltinRegistry::FilesystemProvider> fs);
} // namespace pepp
