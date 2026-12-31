#pragma once

//  Qt Classes
#include <QAbstractListModel>
#include <QString>
#include <Qt>
#include <QtQml/qqmlregistration.h> // Required header for QML_ELEMENT
#include <QtQmlIntegration>

//  Standard C++
#include <unordered_map>

// #include "schematic/component.hpp"
// #include "schematic/orient.hpp"
#include "schematic/pin.hpp"

class PinConstants {
public:
  //  Gadget cannot have data or inheritance
  Q_GADGET
  //  Wrap c++ types in Qt enum so that they can be access in QML
  enum class Direction : uint8_t {
    Top = 0x0,
    Bottom = 0x40,
    Right = 0x80,
    Left = 0xC0,
  };
  Q_ENUM(Direction)

  enum class PinType : uint8_t {
    HighZ = 0,
    Input,
    Output,
    Clock,
  };
  Q_ENUM(PinType)
};

class BluePrintPinModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT

  Q_PROPERTY(QModelIndex currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged FINAL)
  // Q_PROPERTY(CircuitProject *project READ project WRITE setProject NOTIFY projectChanged);
  // Q_PROPERTY(u32 blueprint READ blueprint WRITE setBlueprint NOTIFY blueprintChanged);
  // Q_PROPERTY(QVariant blueprintTypes READ blueprintTypes NOTIFY blueprintChanged);

public:
  enum Role {
    Name = Qt::DisplayRole,
    Id = Qt::UserRole + 1,
    GlobalId,
    ParentId,
    PinType,
    PinDirection,
    // Selected,
    HasPin,
    Hovered,
  };
  Q_ENUM(Role)

  explicit BluePrintPinModel(QObject *parent = nullptr);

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
  /*Q_INVOKABLE*/ const QModelIndex currentIndex() const;
  /*Q_INVOKABLE*/ void setCurrentIndex(const QModelIndex v);
  Q_INVOKABLE void setRows(const int rows);
  Q_INVOKABLE void clearSelected();

  //  Pins are inserted and removed at specific location.
  //  Append is never correct. Use custom invokeables instead
  //  of model insert/remove functions, which allow append.
  Q_INVOKABLE void toggleSelected(const int row);
  Q_INVOKABLE void insertRowAt(const int row, const QString &value = "");
  Q_INVOKABLE void removeRowAt(const int row);

signals:
  void currentIndexChanged();

private:
  bool hasPin(const int row) const;
  //  Index to schematic/pin. Files in schematic do not use QT types.
  //  Number of pins is determine by _rows
  std::unordered_map<int, Pin> _pins;
  QModelIndex _current{};
  int _rows = 12;
};
