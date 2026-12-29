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
#include "core/langs/c/context.hpp"

TEST_CASE("C keyword classification by dialect",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  CompileContext ctx(rv32_data_layout());
  const auto classify = [&](std::string_view name, const CompileOptions &options) {
    return ctx.keywords().classify(ctx.idents().intern(name), options);
  };
  CompileOptions c89;
  c89.std = LangStandard::C89;
  c89.gnu_keywords = false;
  CHECK(!classify("constexpr", c89));
  CHECK(!classify("asm", c89));
  CHECK(!classify("typeof", c89));
  CHECK(!classify("typeof_unqual", c89));
  CHECK(classify("__typeof__", c89) == Keyword::Typeof);
  CHECK(!classify("true", c89));
  CHECK(!classify("false", c89));
  CHECK(!classify("nullptr", c89));
  CHECK(classify("int", c89) == Keyword::Int);
  CHECK(classify("_Bool", c89) == Keyword::Bool);
  CHECK(classify("_Static_assert", c89) == Keyword::StaticAssert);
  CHECK(classify("__asm__", c89) == Keyword::Asm);
  CHECK(classify("__inline", c89) == Keyword::Inline);

  CompileOptions gnu89;
  gnu89.std = LangStandard::C89;
  CHECK(classify("asm", gnu89) == Keyword::Asm);
  CHECK(classify("inline", gnu89) == Keyword::Inline);
  CHECK(classify("typeof", gnu89) == Keyword::Typeof);

  CompileOptions c23;
  c23.std = LangStandard::C23;
  CHECK(classify("constexpr", c23) == Keyword::Constexpr);
  CHECK(classify("_Atomic", c23) == Keyword::Atomic);

  c23.gnu_keywords = false;
  CHECK(!classify("asm", c23));
  CHECK(classify("typeof", c23) == Keyword::Typeof);
  CHECK(classify("__thread", c23) == Keyword::ThreadLocal);
  CHECK(classify("__alignof", c23) == Keyword::Alignof);
  CHECK(classify("__typeof_unqual__", c23) == Keyword::TypeofUnqual);
  CHECK(classify("__FUNCTION__", c23) == Keyword::Func);
  CHECK(classify("__label__", c23) == Keyword::Label);
  CHECK(classify("__auto_type", c23) == Keyword::AutoType);

  CHECK(is_type_keyword(Keyword::Int));
  CHECK(is_type_keyword(Keyword::AutoType));
  CHECK(!is_type_keyword(Keyword::Return));
}
