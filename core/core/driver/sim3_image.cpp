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
#include "core/driver/sim3_image.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/langs/asmb/diagnostic_table.hpp"
#include "core/langs/ldscript/parser.hpp"
#include "core/link/diagnostics_describe.hpp"
#include "core/link/linker_passes.hpp"

namespace {
using namespace pepp::bts;
using Image = std::expected<std::vector<u8>, std::string>;

// The layout of os.ld for os:nuos and os:nubm, with "os." on each output section. The user program's sections join
// usr.text at address 0 in input order, which matches the orphan placement of pep10_user_script when they share flags.
constexpr const char *pep10_script = R"(SECTIONS {
  /DISCARD/ : { *(.debug*) }
  usr.text 0 : { user.*(*) }
  os.memvec 0xFFFB : { os.elf(memvec) }
  os.text ADDR(os.memvec) - SIZEOF(os.text) : { os.elf(text) }
  os.stack ADDR(os.text) - SIZEOF(os.stack) : { os.elf(stack) }
})";

// Returns the lowest load address of an ELF file.
template <ElfBits B, ElfEndian E> std::optional<u64> lowest_load(const PackedElf<B, E> &elf) {
  std::optional<u64> ret;
  for (const auto &phdr : elf.program_headers)
    if (u32(phdr.p_type) == bits::to_underlying(SegmentType::PT_LOAD) && phdr.p_memsz != 0)
      ret = std::min<u64>(ret.value_or(std::numeric_limits<u64>::max()), phdr.p_vaddr);
  return ret;
}

// pas gave the user program one RWX segment at address 0, whose memory reached the OS. usr.text is segment 0, so make
// its memory reach os_low.
template <ElfBits B, ElfEndian E> Image extend_user_ram(std::vector<u8> bytes, u64 os_low) {
  using namespace bits;
  using Phdr = PackedElfPhdr<B, E>;
  const PackedInputElfFile<B, E> elf(std::make_shared<BufferSource>(std::vector<char>(bytes.begin(), bytes.end())));
  if (elf.program_headers.empty() || elf.program_headers[0].p_vaddr != 0)
    return std::unexpected("The user program must start at address 0");
  auto ram = elf.program_headers[0];
  if (ram.p_memsz > os_low)
    return std::unexpected("The user program ends at " + std::to_string(u64(ram.p_memsz)) +
                           ", but the OS starts at " + std::to_string(os_low));
  ram.p_memsz = os_low;
  ram.p_flags = u32(ram.p_flags) | bits::to_underlying(SegmentFlags::PF_R | SegmentFlags::PF_W);
  std::memcpy(bytes.data() + u64(elf.header.e_phoff), &ram, sizeof(Phdr));
  return bytes;
}

// Must read os_elf before the link, which may close os.
template <ElfBits B, ElfEndian E>
Image relink(AnyInputElf os, AnyInputElf user, const PackedInputElfFile<B, E> &os_elf) {
  const auto os_low = lowest_load(os_elf);
  if (!os_low) return std::unexpected("The OS has no loadable segments");
  pepp::tc::DiagnosticTable diagnostics;
  auto script = pepp::tc::ldscript::parse(diagnostics, pep10_script);
  if (diagnostics.count() != 0) throw std::logic_error("sim3_image: malformed script");
  pepp::link::LinkConfig config;
  config.inputs.push_back({pepp::link::LinkInput::Script{std::move(script)}});
  config.inputs.push_back({pepp::link::LinkInput::Opened{"user.o", OpenedInput{std::move(user)}}});
  config.inputs.push_back({pepp::link::LinkInput::Opened{"os.elf", OpenedInput{std::move(os)}}});
  const auto context = pepp::link::do_link(std::move(config));
  if (!context.ok() || !context.output) {
    std::string errors;
    for (const auto &diagnostic : context.diagnostics)
      if (diagnostic.severity != pepp::link::Severity::Warning)
        errors += pepp::link::describe(context, diagnostic) + "\n";
    return std::unexpected(errors);
  }

  const auto image = MappedFileSource(context.output).slice(0, context.output->size());
  const auto bytes = std::as_const(*image).get(0, image->size());
  return extend_user_ram<B, E>(std::vector<u8>(bytes.begin(), bytes.end()), *os_low);
}
} // namespace

Image pepp::tc::sim3_image(bts::AnyInputElf os, bts::AnyInputElf user) {
  auto f = [&](const auto &os_file) -> Image {
    if (!os_file) return std::unexpected("The OS is not an ELF file");
    // Moving os moves only its pointer, so os_elf outlives the move.
    const auto *os_elf = os_file.get();
    return relink(std::move(os), std::move(user), *os_elf);
  };
  return std::visit(f, os);
}
