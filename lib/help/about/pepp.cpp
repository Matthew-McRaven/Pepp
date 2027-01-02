/*
 * Copyright (c) 2024-2026 J. Stanley Warford, Matthew McRaven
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

#include "pepp.hpp"
#include "./version.hpp"
#include "core/resources/about/about.hpp"

QString about::projectRepoURL() { return QString::fromStdString(pepp::about::project_repo_url()); }

QList<about::Maintainer> about::maintainers() {
  QList<Maintainer> ret;
  for (const auto &maintainer : pepp::about::maintainers()) {
    ret.push_back(about::Maintainer{.name = QString::fromStdString(maintainer.name),
                                    .email = QString::fromStdString(maintainer.email)});
  }
  return ret;
}

QList<QString> about::contributors() {
  QList<QString> ret;
  for (const auto &contributor : pepp::about::contributors()) ret.push_back(QString::fromStdString(contributor));
  return ret;
}

QString about::licenseFull() { return QString::fromStdString(pepp::about::license_full()); }

QString about::licenseNotice() { return QString::fromStdString(pepp::about::license_notice()); }

QString about::versionString() {
  using namespace Qt::StringLiterals;
  return u"%1.%2.%3"_s.arg(about::g_MAJOR_VERSION()).arg(about::g_MINOR_VERSION()).arg(about::g_PATCH_VERSION());
}
