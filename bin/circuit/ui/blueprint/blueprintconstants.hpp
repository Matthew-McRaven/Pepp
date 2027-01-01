#pragma once

//  Qt Classes
#include <QObject>
#include <QtQml/qqmlregistration.h> // Required header for QML_ELEMENT
#include <QtQmlIntegration>

//  Constains constants
#include "schematic/orient.hpp"
#include "schematic/pin.hpp"

class BluePrintConstants : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("Cannot create constants in QML")

public:
  //  Wrap c++ types in Qt enum so that they can be access in QML
  enum class PinDirection : uint8_t {
    Top = static_cast<uint8_t>(Direction::Up),      // 3 - 0x0,
    Bottom = static_cast<uint8_t>(Direction::Down), // 2 - 0x40,
    Right = static_cast<uint8_t>(Direction::Right), // 1 - 0x80,
    Left = static_cast<uint8_t>(Direction::Left),   // 0 - 0xC0,
  };
  Q_ENUM(PinDirection)

  enum class PinType : uint8_t {
    HighZ = static_cast<uint8_t>(Pin::PinType::HighZ),
    Input = static_cast<uint8_t>(Pin::PinType::Input),
    Output = static_cast<uint8_t>(Pin::PinType::Output),
    Clock = static_cast<uint8_t>(Pin::PinType::Clock),
  };
  Q_ENUM(PinType)

  static PinDirection convertfrom(Direction dir) { return static_cast<PinDirection>(dir); }
  static PinType convertfrom(Pin::PinType type) { return static_cast<PinType>(type); }
};
