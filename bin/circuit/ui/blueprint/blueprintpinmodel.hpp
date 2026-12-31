#pragma once

//  Qt Classes
#include <QAbstractListModel>
#include <QList>
#include <QObject>
#include <QString>
#include <Qt>
#include <QtQml/qqmlregistration.h> // Required header for QML_ELEMENT
#include <QtQmlIntegration>

//  Standard C++
#include <unordered_map>

#include "schematic/orient.hpp"
#include "schematic/pin.hpp"

class BluePrintPin {
  Q_GADGET
  // QML_VALUE_TYPE(bluePrintPin)

  Q_PROPERTY(uint16_t pinId READ pinId CONSTANT)
  Q_PROPERTY(PinType pinType READ pinType CONSTANT)
  Q_PROPERTY(PinDirection pinDirection READ pinDirection CONSTANT)
  Q_PROPERTY(QString name READ name CONSTANT)

  Pin _pin;

public:
  //  Pin is a copy
  BluePrintPin() = delete;
  BluePrintPin(const Pin &pin) : _pin(pin) {};
  ~BluePrintPin() = default;

  // Can copy and move
  BluePrintPin(const BluePrintPin &) = default;
  BluePrintPin &operator=(const BluePrintPin &) = default;
  BluePrintPin(BluePrintPin &&) noexcept = default;
  BluePrintPin &operator=(BluePrintPin &&) noexcept = default;

  //  Wrap c++ types in Qt enum so that they can be access in QML
  enum class PinDirection : uint8_t {
    Top = static_cast<uint8_t>(Direction::Up),      // 0x0,
    Bottom = static_cast<uint8_t>(Direction::Down), // 0x40,
    Right = static_cast<uint8_t>(Direction::Right), // 0x80,
    Left = static_cast<uint8_t>(Direction::Left),   // 0xC0,
  };
  Q_ENUM(PinDirection)

  enum class PinType : uint8_t {
    HighZ = static_cast<uint8_t>(Pin::PinType::HighZ),
    Input = static_cast<uint8_t>(Pin::PinType::Input),
    Output = static_cast<uint8_t>(Pin::PinType::Output),
    Clock = static_cast<uint8_t>(Pin::PinType::Clock),
  };
  Q_ENUM(PinType)

  QString name() const;
  uint16_t pinId() const;
  PinType pinType() const;
  PinDirection pinDirection() const;
};

class BluePrintPinModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QModelIndex currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged FINAL)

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


  //  Custom functions
  const QModelIndex currentIndex() const;
  void setCurrentIndex(const QModelIndex v);
  Q_INVOKABLE void setRows(const int rows);
  Q_INVOKABLE void clearSelected();

  //  Pins are inserted and removed at specific location.
  //  Append is never correct. Use custom invokeables instead
  //  of model insert/remove functions, which allow append.
  Q_INVOKABLE void toggleSelected(const int row);
  Q_INVOKABLE void insertRowAt(const int row, const QString &value = "");
  Q_INVOKABLE void removeRowAt(const int row);

  Q_INVOKABLE QList<BluePrintPin> pinList();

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
