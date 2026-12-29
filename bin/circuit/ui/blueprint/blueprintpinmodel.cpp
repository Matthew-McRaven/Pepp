#include "BlueprintPinModel.hpp"
#include <QImage>
#include <QPixmap>
// #include "schematic/blueprintlibrary.hpp"

BlueprintPinModel::BlueprintPinModel(QObject *parent) : QAbstractListModel(parent) {}

int BlueprintPinModel::rowCount(const QModelIndex &parent) const { return _rows; }

QVariant BlueprintPinModel::data(const QModelIndex &index, int role) const {
  const int row = index.row();
  if (!index.isValid() || row >= _rows || _pins.empty()) return {};

  // const int col = index.column();

  const auto search = _pins.find(row);
  if (search == _pins.cend()) return {};

  const auto &pin = search->second;

  switch (role) {
  case Role::Name: return QString::fromStdString(pin.name());
  case Role::Id: return pin.pinId().value;
  // case Role::GlobalId: return pin.globalPinId().local_pin_id.value;
  //  case Role::ParentId: return pin.;
  case Role::PinType: pin.pinType();
  case Role::PinDirection: pin.pinDirection();
  }

  //  property not found
  return {};
}

QHash<int, QByteArray> BlueprintPinModel::roleNames() const {
  return {
      {Role::Name, "name"},         {Role::Id, "id"},           {Role::ParentId, "parentId"},
      {Role::GlobalId, "globalId"}, {Role::PinType, "pinType"}, {Role::PinDirection, "pinDirection"},
  };
}

bool BlueprintPinModel::setData(const QModelIndex &index, const QVariant &value, int role) {
  if (!index.isValid()) return {};

  const int row = index.row();
  const int col = index.column();

  //  Set currently selected if value is true
  if (role == Role::Selected && value.toBool()) {
    // setCurrentIndex(index);
    emit dataChanged(index, index);
  }

  // if (_data.setData(DiagramKey{row, col}, value, role)) emit dataChanged(index, index);

  return true;
}
Qt::ItemFlags BlueprintPinModel::flags(const QModelIndex &index) const {
  if (!index.isValid()) return Qt::NoItemFlags;

  return Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable;
}

const QModelIndex BlueprintPinModel::currentIndex() const { return _current; }
void BlueprintPinModel::setCurrentIndex(const QModelIndex v) {
  if (v != _current) {
    _current = v;
    emit currentIndexChanged();
  }
}
void BlueprintPinModel::setRows(int rows) {
  if (rows < 0) return;

  _rows = static_cast<u16>(rows);
}

void BlueprintPinModel::insertRowAt(int row, const QString &value) {
  if (row < 0 || row >= _rows) return;

  //  Notify listeners to model of insert change
  beginInsertRows(QModelIndex(), row, row);
  _pins.try_emplace(static_cast<u16>(row), value.toStdString());
  endInsertRows();
}

// --- Remove Row ---
void BlueprintPinModel::removeRowAt(int row) {
  if (!_pins.contains(row)) return;

  //  Notify listeners to model of removal change
  beginRemoveRows(QModelIndex(), row, row);
  _pins.erase(row);
  endRemoveRows();
}

/*void BlueprintPinModel::setBlueprint(u32 blueprint) {
  if (_blueprintGroupId.value != blueprint) {

    _blueprintGroupId.value = blueprint;
    createBlueprintList();

    emit blueprintChanged();
  }
}*/
