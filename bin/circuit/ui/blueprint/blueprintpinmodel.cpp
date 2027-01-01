#include "blueprintpinmodel.hpp"
#include <QImage>
#include <QPixmap>

QString BluePrintPin::name() const { return QString(_pin.name().c_str()); }
uint16_t BluePrintPin::pinId() const { return static_cast<uint16_t>(_pin.pinId().value); }
BluePrintConstants::PinType BluePrintPin::pinType() const { return BluePrintConstants::convertfrom(_pin.pinType()); }
BluePrintConstants::PinDirection BluePrintPin::pinDirection() const {
  return BluePrintConstants::convertfrom(_pin.pinDirection());
}

BluePrintPinModel::BluePrintPinModel(QObject *parent) : QAbstractListModel(parent) {}

int BluePrintPinModel::rowCount(const QModelIndex &parent) const { return _rows; }

QVariant BluePrintPinModel::data(const QModelIndex &index, int role) const {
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

QHash<int, QByteArray> BluePrintPinModel::roleNames() const {
  return {
      {Role::Name, "name"},         {Role::Id, "id"},           {Role::ParentId, "parentId"},
      {Role::GlobalId, "globalId"}, {Role::PinType, "pinType"}, {Role::PinDirection, "pinDirection"},
      {Role::HasPin, "hasPin"},     {Role::Hovered, "hovered"},
  };
}

bool BluePrintPinModel::setData(const QModelIndex &index, const QVariant &value, int role) {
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
Qt::ItemFlags BluePrintPinModel::flags(const QModelIndex &index) const {
  if (!index.isValid()) return Qt::NoItemFlags;

  return Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable;
}

const QModelIndex BluePrintPinModel::currentIndex() const { return _current; }
void BluePrintPinModel::setCurrentIndex(const QModelIndex index) {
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
void BluePrintPinModel::clearSelected() {

  const QModelIndex oldIndex = _current;
  _current = QModelIndex();
  //  Trigger Q_PROPERTY
  emit currentIndexChanged();
  if (oldIndex.isValid())
    //  Trigger model.data()
    emit dataChanged(oldIndex, oldIndex);
}

void BluePrintPinModel::setRows(const int rows) {
  if (rows < 0) return;

  beginResetModel();
  _rows = rows;
  _pins.clear();
  endResetModel();
}

void BluePrintPinModel::toggleSelected(const int row) {
  if (_pins.contains(row)) {
    //  If pin exists, remove it
    removeRowAt(row);
  } else {
    //  No pin, add one
    insertRowAt(row);
  }
}

void BluePrintPinModel::insertRowAt(const int row, const QString &value) {
  if (row < 0 || row >= _rows) return;

  //  Create default name, value is missing.
  const QString data = value.isEmpty() ? QString("Pin %1").arg(row) : value;

  _pins.try_emplace(row, data.toStdString());

  //  Notify listeners to model of removal change
  const auto index = createIndex(row, 0);
  emit dataChanged(index, index);
}

// --- Remove Row ---
void BluePrintPinModel::removeRowAt(const int row) {
  if (!_pins.contains(row)) return;

  _pins.erase(row);

  //  Notify listeners to model of removal change
  const auto index = createIndex(row, 0);
  emit dataChanged(index, index);
}

QList<BluePrintPin *> BluePrintPinModel::pinList() {
  QList<BluePrintPin *> list;
  list.reserve(_pins.size());

  for (const auto &[id, pin] : _pins) {
    list.append(new BluePrintPin(pin, this));
  }

  return list;
}

/*void BluePrintPinModel::setBlueprint(u32 blueprint) {
  if (_blueprintGroupId.value != blueprint) {

    _blueprintGroupId.value = blueprint;
    createBlueprintList();

    emit blueprintChanged();
  }
}*/
