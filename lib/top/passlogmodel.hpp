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
#include <QStandardItemModel>
#include "core/compile/observe/pass_log.hpp"

// A pass log as a tree with one top-level row per pass.
class PassLogModel : public QStandardItemModel {
  Q_OBJECT
public:
  explicit PassLogModel(QObject *parent = nullptr);
  // The log must come from ssa::run_passes(), which defines the counter indices.
  void setLog(const pepp::tc::observe::PassLog &log);
};
