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
#include "helpmodel.hpp"
#include <deque>
#include "helpdata.hpp"
#include "core/resources/figures/registry_toolchains.hpp"
#include "core/resources/tar_filesystem_provider.hpp"
#include "figure_wrappers.hpp"
#include "settings/settings.hpp"

static const bool dbg = false;

void HelpEntry::addChild(QSharedPointer<HelpEntry> child) {
  _children.push_back(child);
  child->_parent = this->sharedFromThis();
}

void HelpEntry::addChildren(QList<QSharedPointer<HelpEntry>> children) {
  for (auto &child : children) addChild(child);
}

HelpModel::HelpModel(QObject *parent) : QAbstractItemModel{parent} {
  auto set = pepp::settings::AppSettings();
  auto figDirectory = set.general()->figureDirectory();
  _reg = pepp::registry_with_toolchains(pepp::make_figure_filesystem(figDirectory.toStdString()));

  // If you update the following array, YOU MUST UPDATE THE INDEX OF VARIABLE TOO!!!
  auto ex = examples_root(*_reg);
  static_assert(ex.max_size() == 3);
  auto pr = problems_root(*_reg);
  static_assert(pr.max_size() == 3);
  _roots = {
      starting_root(), ui_root(), workflows_root(),   greencard10_root(), greencard9_root(), ex[0], ex[1], ex[2], pr[0],
      pr[1],           pr[2],     macros_root(*_reg), advanced_root(),
  };
  _indexOfFigs = 5;
  _indexOfMacros = 11;
  if (!figDirectory.isEmpty())
    for (int i = _indexOfFigs; i <= _indexOfMacros; ++i) _roots[i]->isExternal = true;

  for (auto &root : _roots) addToIndex(root);
  auto favs = pepp::settings::detail::AppSettingsData::getInstance()->favorites();
  connect(favs, &pepp::settings::FavoriteFigureCategory::favoritesChanged, this, &HelpModel::onFavoritesChanged);
  onFavoritesChanged();
}

QModelIndex HelpModel::index(int row, int column, const QModelIndex &parent) const {
  QModelIndex ret;
  if (row < 0 || column != 0) {
  } else if (!parent.isValid() && row < _roots.size()) ret = createIndex(row, column, _roots[row].data());
  else if (auto casted = ptr(parent); row < casted->_children.size())
    ret = createIndex(row, column, casted->_children[row].data());
  if constexpr (dbg) qDebug() << "HelpModel::index(" << row << "," << column << "," << parent << " ) ->" << ret;
  return ret;
}

QModelIndex HelpModel::parent(const QModelIndex &child) const {
  QModelIndex ret{};
  if (!child.isValid()) {
  } else if (auto cast_child = ptr(child); false) {
  } else if (auto parent = cast_child->_parent.lock(); !parent) {
  } else if (auto grandparent = parent->_parent.lock(); grandparent)
    ret = createIndex(grandparent->_children.indexOf(parent), 0, parent.data());
  else ret = createIndex(_roots.indexOf(parent), 0, parent.data());
  if constexpr (dbg) qDebug() << u"HelpModel::parent(" << child << " ) ->" << ret;
  return ret;
}

int HelpModel::rowCount(const QModelIndex &parent) const {
  auto ret = 0;
  if (!parent.isValid()) ret = _roots.size();
  else ret = ptr(parent)->_children.size();
  if constexpr (dbg) qDebug() << "HelpModel::rowCount(" << parent << " ) ->" << ret;
  return ret;
}

int HelpModel::columnCount(const QModelIndex &parent) const {
  auto ret = 1;
  if constexpr (dbg) qDebug() << "HelpModel::columnCount(" << parent << " ) ->" << ret;
  return ret;
}

QVariant HelpModel::data(const QModelIndex &index, int role) const {
  if constexpr (dbg) qDebug() << "HelpModel::data" << index << role;
  if (!index.isValid()) return QVariant();
  auto entry = ptr(index);
  // After we do a reload, QML will still temporarily hold a pointer to the old entry.
  // Must guard against accessing free'd memory.
  if (entry == nullptr) return QVariant();
  switch (role) {
  case (int)Roles::Category: return static_cast<int>(entry->category);
  case (int)Roles::Tags: return entry->tags;
  case Qt::DisplayRole: [[fallthrough]];
  case (int)Roles::Name:
    if (entry->isExternal) return entry->displayName + " (External)";
    return entry->displayName;
  case (int)Roles::Sort: return entry->sortName;
  case (int)Roles::Delegate: return entry->delegate;
  case (int)Roles::Props: return entry->props;
  case (int)Roles::WIP: return entry->isWIP;
  case (int)Roles::External: return entry->isExternal;
  case (int)Roles::CanFavorite: return entry->canFavorite;
  case (int)Roles::IsFavorite: {
    if (!entry->figureWrapper) return QVariant();
    return entry->isFavorite;
  }
  }
  return QVariant();
}

QHash<int, QByteArray> HelpModel::roleNames() const {
  auto ret = QAbstractItemModel::roleNames();
  ret[static_cast<int>(Roles::Category)] = "category";
  ret[static_cast<int>(Roles::Tags)] = "tags";
  ret[static_cast<int>(Roles::Name)] = "name";
  ret[static_cast<int>(Roles::Sort)] = "sortName";
  ret[static_cast<int>(Roles::Delegate)] = "delegate";
  ret[static_cast<int>(Roles::Props)] = "props";
  ret[static_cast<int>(Roles::WIP)] = "isWIP";
  ret[static_cast<int>(Roles::External)] = "isExternal";
  ret[static_cast<int>(Roles::CanFavorite)] = "canFavorite";
  ret[static_cast<int>(Roles::IsFavorite)] = "isFavorite";
  return ret;
}

QModelIndex HelpModel::indexFromSlug(const QString &slug) {
  QString editable = slug;
  editable.replace("slug://", "");
  QStringList parts = editable.split("/");
  QModelIndex parent;
  QList<QSharedPointer<HelpEntry>> entries = _roots;
  while (!parts.isEmpty() && !entries.isEmpty()) {
    auto part = parts.takeFirst();
    bool found = false;
    int row = 0;
    for (auto &entry : entries) {
      if (entry->slug == part && parts.isEmpty()) {
        return index(row, 0, parent);
      } else if (entry->slug == part) {
        found = true;
        entries = entry->_children;
        parent = index(row, 0, parent);
        break;
      }
      row++;
    }
    if (!found) break;
  }
  return {};
}

void HelpModel::toggleFavorite(const QModelIndex &index) {
  if (auto entry = ptr(index); !entry || !entry->figureWrapper) return;
  else if (auto favs = pepp::settings::detail::AppSettingsData::getInstance()->favorites(); entry->isFavorite)
    favs->removeFavorite(entry->figureWrapper.get());
  else favs->addFavorite(entry->figureWrapper.get());
}

void HelpModel::addToIndex(QSharedPointer<HelpEntry> entry) {
  _indices.insert(reinterpret_cast<ptrdiff_t>(entry.data()));
  for (auto &child : entry->_children) addToIndex(child);
}

void HelpModel::removeFromIndex(QSharedPointer<HelpEntry> entry) {
  _indices.remove(reinterpret_cast<ptrdiff_t>(entry.data()));
  for (auto &child : entry->_children) removeFromIndex(child);
}

void HelpModel::onFavoritesChanged() {
  // Iterate over all elements, looking for those with a FigureWrapper.
  auto favs = pepp::settings::detail::AppSettingsData::getInstance()->favorites();
  std::deque<std::pair<QModelIndex, HelpEntry *>> to_update;
  std::function<void(const QModelIndex &)> recurse = [&](const QModelIndex &index) {
    auto entry = ptr(index);
    if (entry && entry->figureWrapper) to_update.emplace_back(index, entry);
    for (int i = 0; i < rowCount(index); i++) recurse(this->index(i, 0, index));
  };
  recurse(QModelIndex());
  for (const auto &[index, entry] : to_update) {
    int ed = pepp::figure_edition(*entry->figureWrapper->underlying());
    const QString ch = entry->figureWrapper->chapterName();
    const QString fig = entry->figureWrapper->figureName();
    const auto ff = pepp::settings::FavoriteFigure(ed, ch, fig);
    const bool is_fav = favs->contains(ff);
    if (entry->isFavorite != is_fav) {
      entry->isFavorite = is_fav;
      emit dataChanged(index, index, {static_cast<int>(Roles::IsFavorite)});
    }
  }
}

HelpFilterModel::HelpFilterModel(QObject *parent) : QSortFilterProxyModel(parent) {}

void HelpFilterModel::setSourceModel(QAbstractItemModel *sourceModel) {
  if (sourceModel == this->sourceModel()) return;
  QSortFilterProxyModel::setSourceModel(sourceModel);
  QSortFilterProxyModel::setSortRole((int)HelpModel::Roles::Sort);
  emit sourceModelChanged();
}

int HelpFilterModel::architecture() const { return (int)_architecture; }

void HelpFilterModel::setArchitecture(int architecture) {
  const auto converted = static_cast<pepp::Architecture>(architecture);
  if (_architecture == converted) return;
  _architecture = converted;
  invalidateRowsFilter();
  emit architectureChanged();
}

int HelpFilterModel::abstraction() const { return (int)_abstraction; }

void HelpFilterModel::setAbstraction(int as_int) {
  const auto abstraction = static_cast<pepp::Abstraction>(as_int);
  if (_abstraction == abstraction) return;
  _abstraction = abstraction;
  invalidateRowsFilter();
  // qDebug() << "Mask is " << QString::number(bitmask(_architecture, _abstraction), 16).toStdString().c_str();
  emit abstractionChanged();
}

bool HelpFilterModel::showWIPItems() const { return _showWIPItems; }

void HelpFilterModel::setShowWIPItems(bool show) {
  if (_showWIPItems == show) return;
  _showWIPItems = show;
  invalidateRowsFilter();
  emit showWIPItemsChanged();
}

QModelIndex HelpFilterModel::indexFromSlug(const QString &slug) {
  auto sm = sourceModel();
  if (!sm) return {};
  auto casted = qobject_cast<HelpModel *>(sm);
  if (!casted) return {};
  auto source_idx = casted->indexFromSlug(slug);
  if (!source_idx.isValid()) return {};
  if (!filterAcceptsRow(source_idx.row(), source_idx.parent())) return {};
  return mapFromSource(source_idx);
}

void HelpFilterModel::toggleFavorite(const QModelIndex &index) const {
  if (auto sm = sourceModel(); !sm) return;
  else if (auto casted = qobject_cast<HelpModel *>(sm); !casted) return;
  else if (auto source_idx = mapToSource(index); !source_idx.isValid()) return;
  else casted->toggleFavorite(source_idx);
}

bool HelpFilterModel::filterAcceptsRow(int source_row, const QModelIndex &source_parent) const {
  auto sm = sourceModel();
  if (!sm) return false;
  if (_abstraction == pepp::Abstraction::NO_ABS && _architecture == pepp::Architecture::NO_ARCH) {
    return true;
  }
  int32_t mask = bitmask(_architecture, _abstraction);
  auto index = sm->index(source_row, 0, source_parent);
  auto tags = sm->data(index, (int)HelpModel::Roles::Tags).toUInt();
  if (!_showWIPItems && sm->data(index, (int)HelpModel::Roles::WIP).toBool()) return false;
  else return masked(mask, tags);
}

bool HelpFilterModel::lessThan(const QModelIndex &left, const QModelIndex &right) const {
  if (!left.parent().isValid() || !right.parent().isValid()) return left.row() < right.row();
  else return QSortFilterProxyModel::lessThan(left, right);
}
