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

#include "core/langs/c/pp/dependencies.hpp"
#include <catch/catch.hpp>
#include "core/io/in_memory_filesystem_provider.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/preproc.hpp"

using namespace pepp::tc;
using namespace pepp::tc::c;

TEST_CASE("C make rules list the files read and quote their names",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  CompileOptions opts;
  opts.include_dirs = {{.path = "/inc"}, {.path = "/sys", .is_system = true}};
  CompileContext ctx(rv32_data_layout(), opts);
  ctx.vfs().add_file("forced.h", "forced\n");
  ctx.vfs().add_file("/inc/a b.h", "#pragma once\n#include <s.h>\n");
  ctx.vfs().add_file("/inc/shared.h", "");
  // The system header reads shared.h before the main file does.
  ctx.vfs().add_file("/sys/s.h", "#include \"nested.h\"\n#include <shared.h>\n");
  ctx.vfs().add_file("/sys/nested.h", "");
  ctx.vfs().add_file("/proj/$r.bin", "x");
  ctx.vfs().add_file("/proj/main.c",
                     "#include \"a b.h\"\n#include \"a b.h\"\n#include <shared.h>\n#embed \"$r.bin\"\n");

  Preprocessor pp(ctx);
  const std::string includes[] = {"forced.h"};
  REQUIRE(pp.open_file("/proj/main.c", includes));
  CHECK(pp.next_token()->text == "forced");
  while (!pp.next_token()->is_eof()) {
  }
  CHECK_FALSE(ctx.has_errors());

  CHECK(to_make_rule(ctx.sources(), pp.dependencies(), {.targets = {"x.o"}, .include_system_headers = true}) ==
        R"(x.o: /proj/main.c forced.h /inc/a\ b.h /sys/s.h /sys/nested.h \
 /inc/shared.h /proj/$$r.bin
)");
  CHECK(to_make_rule(ctx.sources(), pp.dependencies(), {.targets = {"x.o", "y"}, .use_phony_targets = true}) ==
        R"(x.o y: /proj/main.c forced.h /inc/a\ b.h /inc/shared.h /proj/$$r.bin
forced.h:
/inc/a\ b.h:
/inc/shared.h:
/proj/$$r.bin:
)");
  CHECK(quote_make_name(R"(a\ b#)") == R"(a\\\ b\#)");
}
