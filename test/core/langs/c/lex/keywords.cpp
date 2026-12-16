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

#include <catch/catch.hpp>
#include "core/langs/c/lex/keywords.hpp"
#include "core/langs/c/options.hpp"

TEST_CASE("C keyword classification by dialect", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;

  CompileOptions c89;
  c89.std = CStd::C89;
  c89.gnu_keywords = false;
  CHECK(!classify_keyword("constexpr", c89));
  CHECK(!classify_keyword("asm", c89));
  CHECK(!classify_keyword("typeof", c89));
  CHECK(!classify_keyword("typeof_unqual", c89));
  CHECK(classify_keyword("__typeof__", c89) == Keyword::Typeof);
  CHECK(!classify_keyword("true", c89));
  CHECK(!classify_keyword("false", c89));
  CHECK(!classify_keyword("nullptr", c89));
  CHECK(classify_keyword("int", c89) == Keyword::Int);
  CHECK(classify_keyword("_Bool", c89) == Keyword::Bool);
  CHECK(classify_keyword("_Static_assert", c89) == Keyword::StaticAssert);
  CHECK(classify_keyword("__asm__", c89) == Keyword::Asm);
  CHECK(classify_keyword("__inline", c89) == Keyword::Inline);

  CompileOptions gnu89;
  gnu89.std = CStd::C89;
  CHECK(classify_keyword("asm", gnu89) == Keyword::Asm);
  CHECK(classify_keyword("inline", gnu89) == Keyword::Inline);
  CHECK(classify_keyword("typeof", gnu89) == Keyword::Typeof);

  CompileOptions c23;
  c23.std = CStd::C23;
  CHECK(classify_keyword("constexpr", c23) == Keyword::Constexpr);
  CHECK(classify_keyword("_Atomic", c23) == Keyword::Atomic);

  c23.gnu_keywords = false;
  CHECK(!classify_keyword("asm", c23));
  CHECK(classify_keyword("typeof", c23) == Keyword::Typeof);
  CHECK(classify_keyword("__thread", c23) == Keyword::ThreadLocal);
  CHECK(classify_keyword("__alignof", c23) == Keyword::Alignof);
  CHECK(classify_keyword("__typeof_unqual__", c23) == Keyword::TypeofUnqual);
  CHECK(classify_keyword("__FUNCTION__", c23) == Keyword::Func);
  CHECK(classify_keyword("__label__", c23) == Keyword::Label);
  CHECK(classify_keyword("__auto_type", c23) == Keyword::AutoType);

  CHECK(is_type_keyword(Keyword::Int));
  CHECK(is_type_keyword(Keyword::AutoType));
  CHECK(!is_type_keyword(Keyword::Return));
}
