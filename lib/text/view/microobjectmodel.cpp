#include "microobjectmodel.hpp"

Microcode::Microcode(const pep::uarch::Description &datapath, std::vector<pep::uarch::ControlWord> mc,
                     pepp::bts::Line2Address l2a, QObject *parent)
    : QObject(parent), datapath(datapath), microcode(std::move(mc)), line2addr(l2a) {}

pepp::MicroObjectModel::MicroObjectModel(QObject *parent) : QAbstractTableModel(parent) {}

int pepp::MicroObjectModel::rowCount(const QModelIndex &) const { return _values.size(); }

int pepp::MicroObjectModel::columnCount(const QModelIndex &) const { return _headers.size(); }

QVariant pepp::MicroObjectModel::headerData(int section, Qt::Orientation orientation, int role) const {
  if (orientation == Qt::Horizontal && role == Qt::DisplayRole) return _headers[section];
  else return {};
}

QVariant pepp::MicroObjectModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid()) return {};
  if (role == Qt::DisplayRole && index.row() < _values.size() && index.column() < _headers.size()) {
    int value = _values[index.row()][index.column()];
    if (value == -1) return "";
    else return QString::number(value);
  } else return {};
}

void pepp::MicroObjectModel::setMicrocode(Microcode *microcode) {
  beginResetModel();
  _headers = {};
  _values = {};
  if (microcode != nullptr) {
    const auto &definitions = microcode->datapath.controls;
    _headers.append("Line Number");
    _headers.append("Cycle Number");
    for (const auto &def : definitions) _headers.append(QString::fromUtf8(def.name.data(), def.name.size()));
    for (u32 addr = 0; addr < microcode->microcode.size(); addr++) {
      const auto &line = microcode->microcode[addr];
      QList<int> row;
      row.append(microcode->line2addr.line(addr).value_or(-2) + 1);
      row.append(addr + 1);
      for (const auto &def : definitions) row.append(line.is_enabled(def.signal) ? line.get(def.signal) : -1);
      _values.append(std::move(row));
    }
  }
  endResetModel();
}
