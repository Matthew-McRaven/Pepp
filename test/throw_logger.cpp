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
#include <cstdio>
#include <cstdlib>
#include <cxxabi.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <typeinfo>
#include <unistd.h>

// check_throws_tags.py preloads this override to append the type of each thrown exception to the file $THROW_LOG.
void abi::__cxa_throw(void *object, std::type_info *type, void (*destroy)(void *)) {
  if (const char *path = std::getenv("THROW_LOG")) {
    char *name = abi::__cxa_demangle(type->name(), nullptr, nullptr, nullptr);
    const int file = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    dprintf(file, "%s\n", name ? name : type->name());
    close(file);
    std::free(name);
  }
  reinterpret_cast<decltype(&abi::__cxa_throw)>(dlsym(RTLD_NEXT, "__cxa_throw"))(object, type, destroy);
  __builtin_unreachable();
}
