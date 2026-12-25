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
#include <optional>
#include <string>
#include "core/driver/figure_build.hpp"
#include "spdlog/logger.h"

namespace pepp {
class Book;
}

namespace term {
// Returns the embedded book with the Pep/10 OS and macros.
const pepp::Book &pep10_book();
// Returns a logger that writes to stderr as severity: message.
spdlog::logger stderr_logger(const std::string &name);
// Log every assembler and linker diagnostic of result.
void log_diagnostics(spdlog::logger &log, const std::string &name, const pepp::tc::ExecutableResult &result);
// Log every linker diagnostic of the context.
void log_link_diagnostics(spdlog::logger &log, const pepp::link::LinkContext &context);
// Assemble and link an OS. If os_path is non-null, pull the source code from it rather the book's figures.
// Returns a null executable if the OS fails to build.
pepp::tc::LinkedOS link_os(spdlog::logger &log, const pepp::Book &book, pepp::tc::OSKind kind,
                                const std::optional<std::string> &os_path);
} // namespace term
