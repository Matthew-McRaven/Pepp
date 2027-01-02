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
#include <span>
#include <string_view>
#include "core/integers.h"

namespace pepp::tc::lex {

// A punctuator. Each lexer accepts its own subset.
enum class Punct : u16 {
  LParen,
  RParen,
  Comma,
  Semi,
  QMark,
  LBrack,
  RBrack,
  LBrace,
  RBrace,
  BitNot,
  LAngle,
  LAngleEq,
  LAngle2,
  RAngle,
  RAngleEq,
  RAngle2,
  Bang,
  BangEq,
  Percent,
  Star,
  Slash,
  Caret,
  Eq2,
  Hash,
  Hash2,
  Dot,
  Dot3,
  Colon,
  Colon2,
  Amp,
  Amp2,
  Plus,
  Plus2,
  Minus,
  Minus2,
  Pipe,
  Pipe2,
  Arrow,
  Eq,
  PlusEq,
  MinusEq,
  StarEq,
  SlashEq,
  PercentEq,
  AmpEq,
  PipeEq,
  CaretEq,
  LAngle2Eq,
  RAngle2Eq,
  LAngleBrace,
  RAngleBrace,
};

// Returns the punctuator's characters (e.g., ->).
std::string_view to_string(Punct punct) noexcept;
// Returns the first punctuator of the list that starts the text, or nullopt if none does.
std::optional<Punct> match_punct(std::string_view text, std::span<const Punct> puncts) noexcept;

} // namespace pepp::tc::lex
