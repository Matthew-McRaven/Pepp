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

#include "core/langs/c/debug_info/types.hpp"
#include <catch/catch.hpp>
#include <string>
#include "../../../support/case_files.hpp"
#include "../parse/parser.hpp"
#include "debug_info.hpp"

using namespace c_debug_info_test;
using namespace c_parser_test;
using namespace pepp::bts;

namespace {

// Returns the entries as text, with a DW_TAG_variable for each named declaration in the source.
std::string types_text(CompileContext &ctx, const std::string &source) {
  using enum AttributeNames;
  DebugInfoTree tree;
  TypeEntries types(ctx, tree);
  for (const auto &declaration : parse_source(ctx, source).declarations) {
    if (!declaration.name) continue;
    const auto variable = tree.append_child(tree.root(), Tags::DW_TAG_variable);
    tree.append_attribute(variable, DW_AT_name, AttributeForms::DW_FORM_string,
                          std::string{ctx.idents().text(declaration.name)});
    types.append_type(variable, declaration.type_as_written);
  }
  REQUIRE_FALSE(ctx.has_errors());
  return children_text(tree, tree.root());
}

} // namespace

TEST_CASE("C types become DWARF entries", "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    for (const auto &input : case_files::list("langs/c/debug_info/cases", ".c")) {
      const auto expected = case_files::expected_path(input, data_layout_name(layout), "txt");
      if (!expected) continue;
      CAPTURE(input, data_layout_name(layout));
      CompileContext ctx(layout);
      case_files::check_text(*expected, types_text(ctx, case_files::read(input)));
    }
  }

  // An empty parameter list gives no prototype before C23.
  CompileContext ctx(pep10_data_layout(), {.std = LangStandard::C17});
  const auto text = types_text(ctx, "void (*f)();");
  CHECK_FALSE(text.contains("prototyped"));
  CHECK(text.contains("unspecified_parameters"));
}
