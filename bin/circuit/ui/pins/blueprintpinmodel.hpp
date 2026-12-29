#pragma once

//  Qt Classes
#include <QAbstractListModel>
#include <Qt>
#include <QtQml/qqmlregistration.h> // Required header for QML_ELEMENT
#include <QtQmlIntegration>

//  Standard C++
#include <unordered_map>

#include "schematic/component.hpp"
#include "schematic/orient.hpp"
#include "schematic/pin.hpp"

class BlueprintPinModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT

  Q_PROPERTY(QModelIndex currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged FINAL)
  // Q_PROPERTY(CircuitProject *project READ project WRITE setProject NOTIFY projectChanged);
  // Q_PROPERTY(u32 blueprint READ blueprint WRITE setBlueprint NOTIFY blueprintChanged);
  // Q_PROPERTY(QVariant blueprintTypes READ blueprintTypes NOTIFY blueprintChanged);

public:
  /*enum class PinSide {
    Top = 0x0,
    Bottom = 0x4000,
    Right = 0x8000,
    Left = 0xC000,
  };
  Q_ENUM(PinSide)*/

  //  Wrap c++ types in Qt enum so that they can be access in QML
  Q_ENUM(Direction)
  Q_ENUM(PinType)

  enum Role {
    Name = Qt::DisplayRole,
    Id = Qt::UserRole + 1,
    GlobalId,
    ParentId,
    PinType,
    PinDirection,
    Selected,
  };
  Q_ENUM(Role)
  explicit BlueprintPinModel(QObject *parent = nullptr);

  // Basic functionality:
  int rowCount(const QModelIndex &parent = QModelIndex()) const override;

  QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;

  // Editable:
  bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;

  Qt::ItemFlags flags(const QModelIndex &index) const override;

  // u32 blueprint() const { return _blueprintGroupId.value; }
  // void setBlueprint(u32 blueprint);

  //  Custom functions
  const QModelIndex currentIndex() const;
  void setCurrentIndex(const QModelIndex v);

  //  Pins are inserted and removed at specific location.
  //  Append is never correct. Use custom invokeables instead
  //  of model insert/remove functions, which allow append.
  Q_INVOKABLE void insertRowAt(int row, const QString &value);
  Q_INVOKABLE void removeRowAt(int row);
signals:
  void currentIndexChanged();
  // void blueprintChanged();

private:
  //  Index (Pepp type) to component.
  //  Will likely move to component.hpp file once models are
  //  synchronized.
  std::unordered_map<u16, Pin> _pins;
  QModelIndex _current{};
};
