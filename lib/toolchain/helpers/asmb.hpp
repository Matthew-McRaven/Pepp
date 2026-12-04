#pragma once
#include <elfio/elfio.hpp>
#include <memory>
#include <optional>
#include "core/driver/figure_build.hpp"
#include "project/architectures.hpp"
#include "project/levels.hpp"
#include "sim/debug/line_map.hpp"

namespace pepp {
class Book;
class Figure;
} // namespace pepp

namespace helpers {
// An OS and optional user program assembled and linked for the IDE. Line numbers are 0-based.
class AsmHelper {
public:
  // os supplies linker scripts and the architecture. If non-empty, osText replaces replaces that figure's source code.
  AsmHelper(std::shared_ptr<const pepp::Figure> os, QString osText, std::shared_ptr<const pepp::Book> book);
  void setUserText(QString user);
  // Returns true if the OS and the user program (if set) assembled and linked.
  bool assemble();
  // An error with no line in its program is at line 0. It should be treated as a global error.
  QList<QPair<int, QString>> errorsWithLines(bool os = false);
  // Executable output of assemble+link. nullptr on failure or if assemble() has not been called.
  pepp::tc::ExecutableResult *result(bool os);
  // TODO: should be coming from the project, not the assembler.
  std::string sourceName(bool os) const;
  // Link the OS and the user program into one image for targets::isa::systemFromElf and System::reconfigure.
  // If userObj is set, it replaces the assembled user program.
  QSharedPointer<ELFIO::elfio> elf(std::optional<std::vector<quint8> *> userObj = std::nullopt);
  QStringList listing(bool os);
  QStringList formattedUserSource();
  QList<quint8> userBytes();
  // A .pepo file. Pep/9's ends in zz.
  QString userObjectCode();
  Lines2Addresses address2Lines(bool os);

private:
  std::shared_ptr<const pepp::Figure> _os;
  QString _osText;
  std::shared_ptr<const pepp::Book> _book;
  std::optional<QString> _user = std::nullopt;

  pepp::tc::LinkedOS _linkedOS;
  std::optional<pepp::tc::ExecutableResult> _linkedUser;
  // Error and Fatal diagnostics, collected by assemble().
  QList<QPair<int, QString>> _osErrors, _userErrors;
};

} // namespace helpers
