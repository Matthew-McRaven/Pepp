#include "as.hpp"
#include <fstream>
#include <iostream>
#include "../frontend.hpp"
#include "../link_os.hpp"
#include "core/driver/figure_build.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/langs/asmb/debug_macro.hpp"

namespace {
// Like term::write_output(), but for a list of lines.
bool write_lines(const std::string &path, const std::vector<std::string> &lines) {
  std::string text;
  for (const auto &line : lines) text += line + "\n";
  return term::write_output(path, text);
}

// Like write_lines(), but writes to stderr for '-'.
bool write_errors(const std::string &path, const std::vector<std::string> &lines) {
  if (path != "-") return write_lines(path, lines);
  for (const auto &line : lines) std::cerr << line << "\n";
  return true;
}
} // namespace

AsTask::AsTask(Options &opts, ArchOptions arch_opts)
    : _opts(opts), _arch_opts(std::move(arch_opts)) {}

int AsTask::run() {
  if (_opts.arch == pepp::Architecture::NO_ARCH) {
    std::cerr << "Error: No architecture specified. Use -march to specify an architecture.\n";
    return 1;
  }
  auto prepared = std::visit([this](const auto &arch_opts) { return prepare(arch_opts); }, _arch_opts);
  if (!prepared) {
    write_errors(_opts.file_errs, {"Error: " + prepared.error()});
    return 1;
  }
  auto &options = *prepared;
  //  Provide names for .debug_line's units after the file parameters when they're not from standard io.
  pepp::tc::asmb::DebugLineFiles debug_files{.directory = term::current_directory()};
  if (_opts.file_sources.size() == 1 && _opts.file_sources[0] != "-") debug_files.source = _opts.file_sources[0];
  if (_opts.listing_enable && _opts.file_listing != "-") debug_files.listing = _opts.file_listing;
  std::visit([&](auto &arch_options) { arch_options.debug_files = debug_files; }, options);
  pepp::tc::FormattingOptions formatting{.listing_options = _opts.listing_options,
                                         .source = _opts.format_source_enable};
  if (_opts.listing_enable) formatting.listings.insert(pepp::tc::asmb::ListingKind::Assembler);

  // Extract text for all input files...
  std::vector<std::string> sources;
  for (const auto &file_source : _opts.file_sources) {
    std::string tmp;
    if (file_source == "-") {
      tmp.append(std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>());
    } else {
      std::ifstream source_file(file_source, std::ios::binary);
      if (!source_file.is_open()) {
        std::cerr << "Error: Could not open source file: " << file_source << "\n";
        return 1;
      }
      // Read the entire file into a string via a single read operation.
      source_file.seekg(0, std::ios::end);
      tmp.resize(source_file.tellg());
      source_file.seekg(0);
      source_file.read(tmp.data(), tmp.size());
    }
    sources.push_back(std::move(tmp));
  }

  // ... and concatenate those file contents into a single newline-delimited string.
  std::string source_contents = "";
  {
    int total_size = 0;
    for (const auto &s : sources) total_size += s.size();
    total_size += sources.size() - 1; // for newlines between files

    source_contents.reserve(total_size);
    for (const auto &s : sources) {
      source_contents.append(s);
      source_contents.append("\n");
    }
  }

  auto result = pepp::tc::assemble(options, formatting, std::move(source_contents));
  // After a failed write, continue so that the diagnostics are still written.
  bool written = !result.formatted_source || write_lines(_opts.file_fmt_source, *result.formatted_source);
  if (result.listings.contains(pepp::tc::asmb::ListingKind::Assembler)) {
    const auto listing = result.listing();
    if (!listing) {
      write_errors(_opts.file_errs, {"Could not list the program: " + listing.error()});
      return 1;
    }
    written &= write_lines(_opts.file_listing, *listing);
  }
  if (result.diagnostics.count() > 0) {
    // Write diagnostics either to the designated error file, which is cerr by default.
    using pepp::tc::Severity;
    const auto errors = result.diagnostics.count(Severity::Error);
    const auto warnings = std::to_string(result.diagnostics.count() - errors) + " warning(s):";
    std::vector<std::string> diag_lines;
    diag_lines.reserve(result.diagnostics.count() + 1);
    if (result.ok()) diag_lines.push_back("Assembly succeeded with " + warnings);
    else diag_lines.push_back("Assembly failed with " + std::to_string(errors) + " error(s) and " + warnings);
    for (const auto &[_, diag] : result.diagnostics) {
      diag_lines.push_back((diag.severity == Severity::Warning ? "Warning: " : "Error: ") + diag.message);
      for (const auto &note : diag.notes) diag_lines.push_back("Note: " + note.message);
    }
    written &= write_errors(_opts.file_errs, diag_lines);
  }
  if (!result.ok() || !written) return 1;

  std::ofstream out(_opts.file_elf, std::ios::binary);
  if (!out) {
    write_errors(_opts.file_errs, {"Could not open " + _opts.file_elf + " for writing"});
    return 1;
  }
  pepp::tc::asmb::write_elf(*result.elf(), out);
  if (!out.flush()) {
    write_errors(_opts.file_errs, {"Could not write " + _opts.file_elf});
    return 1;
  }

  return 0;
}

std::expected<pepp::tc::DriverOptions, std::string> AsTask::prepare(const RISCVOptions &arch) {
  return pepp::tc::RISCVDriverOptions{.symdefs = _opts.symdefs, .extensions = arch.extensions};
}

std::expected<pepp::tc::DriverOptions, std::string> AsTask::prepare(const PEP10Options &arch) {
  using pepp::tc::MacroTable;
  std::shared_ptr<MacroTable> macros = nullptr;
  if (arch.default_macros) {
    auto book_macros = pepp::tc::pep10_book_macros(term::pep10_book());
    if (!book_macros) return std::unexpected(book_macros.error());
    macros = std::move(*book_macros);
  }
  for (const auto &path : arch.macro_files) {
    const auto source = pepp::bts::MappedFileSource::open(path);
    const auto elf = source ? pepp::bts::try_open_input_elf(source) : std::nullopt;
    if (!elf) return std::unexpected(path + " is not a readable ELF file");
    auto file_macros = pepp::tc::asmb::read_macro_table(*elf, std::move(macros));
    if (!file_macros) return std::unexpected(path + ": " + file_macros.error());
    macros = std::move(*file_macros);
  }
  return pepp::tc::Pep10DriverOptions{.symdefs = _opts.symdefs, .macros = macros};
}

std::expected<pepp::tc::DriverOptions, std::string> AsTask::prepare(const PEP9Options &) {
  return pepp::tc::Pep9DriverOptions{.symdefs = _opts.symdefs};
}
