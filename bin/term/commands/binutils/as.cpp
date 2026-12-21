#include "as.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include "core/driver/figure_build.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/langs/asmb/debug_macro.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"

namespace {
// Writes each line followed by a newline to `path`, or to `default_out` when path == "-".
void write_lines(const std::string &path, const std::vector<std::string> &lines,
                  std::ostream &default_out = std::cout) {
  if (path == "-") {
    for (const auto &line : lines) default_out << line << "\n";
    return;
  }
  std::ofstream out(path, std::ios::binary);
  if (!out.is_open()) {
    std::cerr << "Error: Could not open output file: " << path << "\n";
    return;
  }
  for (const auto &line : lines) out << line << "\n";
}
} // namespace

AsTask::AsTask(Options &opts, ArchOptions arch_opts, QObject *parent)
    : Task(parent), _opts(opts), _arch_opts(std::move(arch_opts)) {}

void AsTask::run() {
  if (_opts.arch == pepp::Architecture::NO_ARCH) {
    std::cerr << "Error: No architecture specified. Use -march to specify an architecture.\n";
    return emit finished(1);
  }
  auto prepared = std::visit([this](const auto &arch_opts) { return prepare(arch_opts); }, _arch_opts);
  if (!prepared) {
    write_lines(_opts.file_errs, {"Error: " + prepared.error()}, std::cerr);
    return emit finished(1);
  }
  auto &cfg = *prepared;
  //  Provide names for .debug_line's units after the file parameters when they're not from standard io.
  pepp::tc::DebugLineFiles debug_files;
  std::error_code cwd_error;
  if (const auto cwd = std::filesystem::current_path(cwd_error); !cwd_error) debug_files.directory = cwd.string();
  if (_opts.file_sources.size() == 1 && _opts.file_sources[0] != "-") debug_files.source = _opts.file_sources[0];
  if (_opts.listing_enable && _opts.file_listing != "-") debug_files.listing = _opts.file_listing;
  std::visit([&](auto &arch_cfg) { arch_cfg.debug_files = debug_files; }, cfg);
  pepp::tc::FormattingConfig fmt_cfg{.listing_config = _opts.listing_config, .source = _opts.format_source_enable};
  if (_opts.listing_enable) fmt_cfg.listings.insert(pepp::tc::ListingKind::Assembler);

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
        return emit finished(1);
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

  auto result = pepp::tc::assemble(cfg, fmt_cfg, std::move(source_contents));
  if (result.formatted_source) write_lines(_opts.file_fmt_source, *result.formatted_source);
  if (result.listings.contains(pepp::tc::ListingKind::Assembler)) {
    const auto listing = result.listing();
    if (!listing) {
      write_lines(_opts.file_errs, {"Could not list the program: " + listing.error()}, std::cerr);
      return emit finished(1);
    }
    write_lines(_opts.file_listing, *listing);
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
    write_lines(_opts.file_errs, diag_lines, std::cerr);
  }
  if (!result.ok()) return emit finished(1);

  std::ofstream out(_opts.file_elf, std::ios::binary);
  if (!out) {
    write_lines(_opts.file_errs, {"Could not open " + _opts.file_elf + " for writing"}, std::cerr);
    return emit finished(1);
  }
  pepp::tc::write_elf(*result.elf(), out);
  if (!out.flush()) {
    write_lines(_opts.file_errs, {"Could not write " + _opts.file_elf}, std::cerr);
    return emit finished(1);
  }

  return emit finished(0);
}

std::expected<pepp::tc::DriverConfig, std::string> AsTask::prepare(const RISCVOptions &) {
  return pepp::tc::RISCVDriverConfig{.symdefs = _opts.symdefs};
}

std::expected<pepp::tc::DriverConfig, std::string> AsTask::prepare(const PEP10Options &arch) {
  using pepp::tc::MacroRegistry;
  std::shared_ptr<MacroRegistry> macros = nullptr;
  if (arch.default_macros) {
    const pepp::BuiltinRegistry books(pepp::TarFilesystemProvider::embedded());
    if (const auto book = books.find_book(pepp::edition_name(6))) {
      auto book_macros = pepp::tc::pep10_book_macros(*book);
      if (!book_macros) return std::unexpected(book_macros.error());
      macros = std::move(*book_macros);
    } else macros = std::make_shared<MacroRegistry>();
  }
  for (const auto &path : arch.macro_files) {
    const auto source = pepp::bts::MappedFileSource::open(path);
    const auto elf = source ? pepp::bts::try_open_input_elf(source) : std::nullopt;
    if (!elf) return std::unexpected(path + " is not a readable ELF file");
    auto file_macros = pepp::tc::read_macro_registry(*elf, std::move(macros));
    if (!file_macros) return std::unexpected(path + ": " + file_macros.error());
    macros = std::move(*file_macros);
  }
  return pepp::tc::Pep10DriverConfig{.symdefs = _opts.symdefs, .macros = macros};
}

std::expected<pepp::tc::DriverConfig, std::string> AsTask::prepare(const PEP9Options &) {
  return pepp::tc::Pep9DriverConfig{.symdefs = _opts.symdefs};
}
