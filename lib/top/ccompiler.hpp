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
#pragma once
#include <QObject>
#include <QtQmlIntegration>
#include "passlogmodel.hpp"

// A C to Pep/10 compiler for the temporary C Test mode.
class CCompiler : public QObject {
  Q_OBJECT
  // IL after the optimization passes. Empty if the front end or an optimization pass fails.
  Q_PROPERTY(QString il READ il NOTIFY compiled)
  // Empty if any stage fails.
  Q_PROPERTY(QString assembly READ assembly NOTIFY compiled)
  Q_PROPERTY(QString diagnostics READ diagnostics NOTIFY compiled)
  // Lists each finished pass, even if a later stage fails.
  Q_PROPERTY(QAbstractItemModel *passLog READ passLog CONSTANT)
  QML_ELEMENT

public:
  explicit CCompiler(QObject *parent = nullptr);
  QString il() const { return _output.il; }
  QString assembly() const { return _output.assembly; }
  QString diagnostics() const { return _output.diagnostics; }
  QAbstractItemModel *passLog() { return &_passLog; }
  // The optimization level must be 0 to 2.
  Q_INVOKABLE void compile(const QString &source, int level);

  struct Output {
    QString il, assembly, diagnostics;
  };

signals:
  void compiled();

private:
  Output _output;
  PassLogModel _passLog;
};
