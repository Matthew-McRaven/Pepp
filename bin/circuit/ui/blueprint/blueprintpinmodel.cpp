#include "BlueprintPinModel.hpp"
#include <QImage>
#include <QPixmap>

BlueprintPinModel::BlueprintPinModel(QObject *parent) : QAbstractListModel(parent) {}

int BlueprintPinModel::rowCount(const QModelIndex &parent) const { return _rows; }

QVariant BlueprintPinModel::data(const QModelIndex &index, int role) const {
  const int row = index.row();
  if (!index.isValid() || row < 0 || row >= _rows) return {};

  //  Hover state is not saved in pin data.
  if (role == Role::Hovered) {
    return index == _current;
  }

  const auto search = _pins.find(row);
  if (search == _pins.cend()) return {};

  const auto &pin = search->second;

  //  Certain roles are triggers for retrieving pin data.
  switch (role) {
  case Role::Name: return QString::fromStdString(pin.name());
  case Role::Id: return pin.pinId().value;
  // case Role::GlobalId: return pin.globalPinId().local_pin_id.value;
  //  case Role::ParentId: return pin.;
  // case Role::PinType: return pin.pinType();
  // case Role::PinDirection: return pin.pinDirection();
  case Role::HasPin: return _pins.contains(row);
  }

  //  property not found
  return {};
}

QHash<int, QByteArray> BlueprintPinModel::roleNames() const {
  return {
      {Role::Name, "name"},         {Role::Id, "id"},           {Role::ParentId, "parentId"},
      {Role::GlobalId, "globalId"}, {Role::PinType, "pinType"}, {Role::PinDirection, "pinDirection"},
      {Role::HasPin, "hasPin"},     {Role::Hovered, "hovered"},
  };
}

bool BlueprintPinModel::setData(const QModelIndex &index, const QVariant &value, int role) {
  if (!index.isValid()) return {};

  // const int row = index.row();
  // const int col = index.column();

  //  Set currently selected if value is true
  if (role == Role::Hovered && value.toBool()) {
    _current = index;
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
void BlueprintPinModel::setCurrentIndex(const QModelIndex index) {
  if (index != _current) {
    //  Remove old selection
    clearSelected();

    //  Set new selection
    _current = index;
    //  Notify listeners of model to change
    emit dataChanged(index, index);
    emit currentIndexChanged();
    if (_current.isValid())
      //  Trigger model.data()
      emit dataChanged(_current, _current);
  }
}

// --- Remove Row ---
void BlueprintPinModel::clearSelected() {

  const QModelIndex oldIndex = _current;
  _current = QModelIndex();
  //  Trigger Q_PROPERTY
  emit currentIndexChanged();
  if (oldIndex.isValid())
    //  Trigger model.data()
    emit dataChanged(oldIndex, oldIndex);
}

void BlueprintPinModel::setRows(const int rows) {
  if (rows < 0) return;

  beginResetModel();
  _rows = rows;
  _pins.clear();
  endResetModel();
}

void BlueprintPinModel::toggleSelected(const int row) {
  if (_pins.contains(row)) {
    //  If pin exists, remove it
    removeRowAt(row);
  } else {
    //  No pin, add one
    insertRowAt(row);
  }
}

void BlueprintPinModel::insertRowAt(const int row, const QString &value) {
  if (row < 0 || row >= _rows) return;

  //  Create default name, value is missing.
  const QString data = value.isEmpty() ? QString("Pin %1").arg(row) : value;

  _pins.try_emplace(row, data.toStdString());

  //  Notify listeners to model of removal change
  const auto index = createIndex(row, 0);
  emit dataChanged(index, index);
}

// --- Remove Row ---
void BlueprintPinModel::removeRowAt(const int row) {
  if (!_pins.contains(row)) return;

  _pins.erase(row);

  //  Notify listeners to model of removal change
  const auto index = createIndex(row, 0);
  emit dataChanged(index, index);
}

/*void BlueprintPinModel::setBlueprint(u32 blueprint) {
  if (_blueprintGroupId.value != blueprint) {

    _blueprintGroupId.value = blueprint;
    createBlueprintList();

    emit blueprintChanged();
  }
}*/
