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

#include "core/compile/lex/punct.hpp"
#include <array>
#include <utility>
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::lex {
namespace {
struct PunctText {
  std::string_view text;
  Punct punct;
};

constexpr std::array punct_text{
    PunctText{"(", Punct::LParen},      PunctText{")", Punct::RParen},       PunctText{",", Punct::Comma},
    PunctText{";", Punct::Semi},        PunctText{"?", Punct::QMark},        PunctText{"[", Punct::LBrack},
    PunctText{"]", Punct::RBrack},      PunctText{"{", Punct::LBrace},       PunctText{"}", Punct::RBrace},
    PunctText{"~", Punct::BitNot},      PunctText{"<", Punct::LAngle},       PunctText{"<=", Punct::LAngleEq},
    PunctText{"<<", Punct::LAngle2},    PunctText{">", Punct::RAngle},       PunctText{">=", Punct::RAngleEq},
    PunctText{">>", Punct::RAngle2},    PunctText{"!", Punct::Bang},         PunctText{"!=", Punct::BangEq},
    PunctText{"%", Punct::Percent},     PunctText{"*", Punct::Star},         PunctText{"/", Punct::Slash},
    PunctText{"^", Punct::Caret},       PunctText{"==", Punct::Eq2},         PunctText{"#", Punct::Hash},
    PunctText{"##", Punct::Hash2},      PunctText{".", Punct::Dot},          PunctText{"...", Punct::Dot3},
    PunctText{":", Punct::Colon},       PunctText{"::", Punct::Colon2},      PunctText{"&", Punct::Amp},
    PunctText{"&&", Punct::Amp2},       PunctText{"+", Punct::Plus},         PunctText{"++", Punct::Plus2},
    PunctText{"-", Punct::Minus},       PunctText{"--", Punct::Minus2},      PunctText{"|", Punct::Pipe},
    PunctText{"||", Punct::Pipe2},      PunctText{"->", Punct::Arrow},       PunctText{"=", Punct::Eq},
    PunctText{"+=", Punct::PlusEq},     PunctText{"-=", Punct::MinusEq},     PunctText{"*=", Punct::StarEq},
    PunctText{"/=", Punct::SlashEq},    PunctText{"%=", Punct::PercentEq},   PunctText{"&=", Punct::AmpEq},
    PunctText{"|=", Punct::PipeEq},     PunctText{"^=", Punct::CaretEq},     PunctText{"<<=", Punct::LAngle2Eq},
    PunctText{">>=", Punct::RAngle2Eq}, PunctText{"<{", Punct::LAngleBrace}, PunctText{"}>", Punct::RAngleBrace},
};
static_assert(bits::in_enum_order(punct_text, &PunctText::punct));
static_assert(punct_text.size() == std::to_underlying(Punct::RAngleBrace) + 1u);
} // namespace

std::string_view to_string(Punct punct) noexcept { return punct_text[std::to_underlying(punct)].text; }

std::optional<Punct> match_punct(std::string_view text, std::span<const Punct> puncts) noexcept {
  for (const Punct punct : puncts)
    if (text.starts_with(to_string(punct))) return punct;
  return std::nullopt;
}

} // namespace pepp::tc::lex
