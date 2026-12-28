#pragma once

//  Qt Classes
#include <QAbstractListModel>
#include <Qt>
#include <QtQml/qqmlregistration.h> // Required header for QML_ELEMENT
#include <QtQmlIntegration>

//  Standard C++
#include <unordered_map>

// #include "schematic/blueprintlibrary.hpp"
// #include "schematic/circuitproject.hpp"
#include "schematic/component.hpp"

class BlueprintPinModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT

  // Q_PROPERTY(CircuitProject *project READ project WRITE setProject NOTIFY projectChanged);
  // Q_PROPERTY(u32 blueprint READ blueprint WRITE setBlueprint NOTIFY blueprintChanged);
  // Q_PROPERTY(QVariant blueprintTypes READ blueprintTypes NOTIFY blueprintChanged);

public:
  enum class PinSide {
    Top = 0x0,
    Bottom = 0x4000,
    Right = 0x8000,
    Left = 0xC000,
  };
  Q_ENUM(PinSide)

  enum Role {
    Name = Qt::DisplayRole,
    Id = Qt::UserRole + 1,
    GlobalId,
    ParentId,
    PinType,
    PinDirection,
  };
  Q_ENUM(Role)
  explicit BlueprintPinModel(QObject *parent = nullptr);

  // Basic functionality:
  int rowCount(const QModelIndex &parent = QModelIndex()) const override;

  QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;
  // CircuitProject *project() const { return _project; }
  // void setProject(CircuitProject *project = nullptr);

  // u32 blueprint() const { return _blueprintGroupId.value; }
  // void setBlueprint(u32 blueprint);

  // QVariant blueprintTypes() { return QVariant::fromValue(_currentBlueprints); }
  //  Q_INVOKABLE QVariant blueprintCount() { return QVariant::fromValue(_currentBlueprints.size()); }
  //   Q_INVOKABLE u32 blueprint(int index) const;

signals:
  // void projectChanged();
  // void blueprintChanged();

private:
  //  Index (Pepp type) to component
  std::unordered_map<u16, Component::Pin> pins;

  // CircuitProject *_project = nullptr;
  // schematic::BlueprintGroupID _blueprintGroupId{};
  // QVariantList _currentBlueprints;
};
