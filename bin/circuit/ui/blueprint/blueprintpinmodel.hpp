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

#include "blueprintconstants.hpp"

class BluePrintPin : public QObject {
  Q_OBJECT

  Q_PROPERTY(uint16_t pinId READ pinId CONSTANT)
  Q_PROPERTY(BluePrintConstants::PinType pinType READ pinType CONSTANT)
  Q_PROPERTY(BluePrintConstants::PinDirection pinDirection READ pinDirection CONSTANT)
  Q_PROPERTY(QString name READ name CONSTANT)

  Pin _pin;

public:
  //  Pin is a copy
  BluePrintPin() = delete;
  explicit BluePrintPin(const Pin &pin, QObject *parent = nullptr) : QObject(parent), _pin(pin) {};
  ~BluePrintPin() = default;

  QString name() const;
  uint16_t pinId() const;
  BluePrintConstants::PinType pinType() const;
  BluePrintConstants::PinDirection pinDirection() const;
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

  Q_INVOKABLE QList<BluePrintPin *> pinList();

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
