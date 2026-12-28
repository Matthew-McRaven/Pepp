#include "asmb.hpp"
#include <sstream>
#include "core/driver/sim3_image.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/figure.hpp"

namespace {
using namespace pepp::tc;

QStringList to_qt(const std::vector<std::string> &lines) {
  QStringList ret;
  ret.reserve(static_cast<qsizetype>(lines.size()));
  for (const auto &line : lines) ret.push_back(QString::fromStdString(line));
  return ret;
}

// Append the Error and Fatal diagnostics of result to errors.
void collect_errors(ExecutableResult &result, QList<QPair<int, QString>> &errors) {
  result.for_each_diagnostic([&](const SourceDiagnostic &diagnostic) {
    if (diagnostic.severity < Severity::Error) return;
    const int line = diagnostic.line == 0 ? 0 : static_cast<int>(diagnostic.line) - 1;
    errors.push_back({line, QString::fromUtf8(diagnostic.message.data(), diagnostic.message.size())});
  });
}

const std::string user_source_name = "user.pep";

// Map the 0-based line of each row to its start address. rows must contain post-link memory addresses.
std::vector<std::pair<int, u32>> line_addresses(const std::vector<pepp::bts::LineRange> &rows) {
  std::vector<std::pair<int, u32>> ret;
  ret.reserve(rows.size());
  for (const auto &row : rows) ret.emplace_back(static_cast<int>(row.line) - 1, static_cast<u32>(row.start));
  return ret;
}

// Map the source and assembler listing lines of result's only source to linked addresses. Empty if it did not link.
// Always use the primary file (index 0) because the IDE does not support having more than one open file.
Lines2Addresses line_maps(ExecutableResult &result) {
  const auto *object = result.assemblies[0].elf();
  const auto &listings = result.assemblies[0].listings;
  const auto listing = listings.find(asmb::ListingKind::Assembler);
  if (object == nullptr || listing == listings.end()) return {};
  const auto source = result.linked_rows(0, object->source_lines);
  const auto listed = result.linked_rows(0, listing->second.rows);
  if (!source || !listed) return {};
  return Lines2Addresses(line_addresses(*source), line_addresses(*listed));
}

} // namespace

helpers::AsmHelper::AsmHelper(std::shared_ptr<const pepp::Figure> os, QString osText,
                              std::shared_ptr<const pepp::Book> book)
    : _os(std::move(os)), _osText(std::move(osText)), _book(std::move(book)) {}

void helpers::AsmHelper::setUserText(QString user) { _user = user; }

bool helpers::AsmHelper::assemble() {
  _linkedOS = {};
  _linkedUser.reset();
  _osErrors.clear(), _userErrors.clear();
  auto script = parse_os_script(*_os);
  if (!script) {
    _osErrors.push_back({0, QStringLiteral("The OS has no linker script")});
    return false;
  }
  _linkedOS = link_pep_os(_os->arch(), _os->name_full(), _osText.toStdString(), std::move(*script), *_book);
  collect_errors(*_linkedOS.executable, _osErrors);
  if (!_linkedOS.executable->ok()) return false;
  else if (!_user) return true;

  auto formatting = default_formatting(_linkedOS.arch);
  formatting.source = true;
  formatting.listings = {asmb::ListingKind::Assembler};
  _linkedUser = link_pep_user(user_source_name, _user->toStdString(), _linkedOS, formatting);
  collect_errors(*_linkedUser, _userErrors);
  return _linkedUser->ok();
}

QList<QPair<int, QString>> helpers::AsmHelper::errorsWithLines(bool os) { return os ? _osErrors : _userErrors; }

pepp::tc::ExecutableResult *helpers::AsmHelper::result(bool os) {
  if (os) return _linkedOS.executable.get();
  return _linkedUser ? &*_linkedUser : nullptr;
}

std::string helpers::AsmHelper::sourceName(bool os) const { return os ? _os->name_full() : user_source_name; }

QSharedPointer<ELFIO::elfio> helpers::AsmHelper::elf(std::optional<std::vector<quint8> *> userObj) {
  if (_linkedOS.executable == nullptr || !_linkedOS.executable->ok()) return nullptr;
  auto relink = parse_os_script(*_os, "relink");
  if (!relink) return nullptr;
  // Relink the user's object rather than its bytes, so that the image keeps the user's symbols.
  auto *object = _linkedUser ? _linkedUser->assemblies[0].elf() : nullptr;
  // sim3_image needs a user segment at 0. Without user bytes no segment would be created. A single 0 byte solves this
  // problem.
  static const std::vector<u8> placeholder{0};
  const auto &bytes = userObj && !(*userObj)->empty() ? **userObj : placeholder;
  const auto linked = object && _linkedUser->ok() ? pep_object_bytes(*_linkedUser) : std::vector<u8>{};
  const bool relocatable = !userObj && linked && !linked->empty();
  auto user = relocatable ? to_input_elf(*object) : pep_object_elf(_os->arch(), bytes);
  auto image = sim3_image(_linkedOS.executable->open(), std::move(user), std::move(*relink));
  if (!image) {
    qWarning() << "Could not relink the OS and user program:" << QString::fromStdString(image.error());
    return nullptr;
  }
  std::istringstream stream(std::string(image->begin(), image->end()), std::ios::binary);
  auto ret = QSharedPointer<ELFIO::elfio>::create();
  if (!ret->load(stream)) return nullptr;
  return ret;
}

QStringList helpers::AsmHelper::listing(bool os) {
  auto *result = os ? _linkedOS.executable.get() : _linkedUser ? &*_linkedUser : nullptr;
  if (result == nullptr) return {};
  const auto listing = result->listing(0);
  return listing ? to_qt(*listing) : QStringList{};
}

QStringList helpers::AsmHelper::formattedUserSource() {
  if (!_linkedUser) return {};
  const auto &source = _linkedUser->assemblies[0].formatted_source;
  return source ? to_qt(*source) : QStringList{};
}

QList<quint8> helpers::AsmHelper::userBytes() {
  if (!_linkedUser || !_linkedUser->ok()) return {};
  const auto bytes = pep_object_bytes(*_linkedUser);
  return bytes ? QList<quint8>(bytes->begin(), bytes->end()) : QList<quint8>{};
}

QString helpers::AsmHelper::userObjectCode() {
  if (!_linkedUser || !_linkedUser->ok()) return {};
  const auto code = pep_object_code(*_linkedUser, _os->arch() == pepp::Architecture::PEP9);
  return code ? QString::fromStdString(*code) : QString{};
}

Lines2Addresses helpers::AsmHelper::address2Lines(bool os) {
  if (os && _linkedOS.executable != nullptr) return line_maps(*_linkedOS.executable);
  else if (!os && _linkedUser) return line_maps(*_linkedUser);
  return {};
}
