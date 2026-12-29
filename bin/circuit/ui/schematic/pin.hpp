#pragma once

//  C++ standard library
#include <string>
using namespace std::string_literals;

//  Pepp classes
#include "common_types.hpp"
#include "core/integers.h"
#include "schematic/orient.hpp"

class Pin {
public:
  //  Remove from BluePrint.hpp when refactoring.
  enum class PinType : u8 {
    HighZ = 0,
    Input,
    Output,
    Clock,
  };

private:
  schematic::ComponentID _componentId;
  schematic::LocalPinID _pinId;
  schematic::Rectangle _geometry;
  PinType _type = PinType::HighZ;
  Direction _side = Direction::Left;
  std::string _name;

public:
  Pin() = default;
  explicit Pin(const std::string &name);
  ~Pin() = default;

  // Can copy and move
  Pin(const Pin &) = default;
  Pin &operator=(const Pin &) = default;
  Pin(Pin &&) noexcept = default;
  Pin &operator=(Pin &&) noexcept = default;

  //  Getter/setters
  schematic::LocalPinID pinId() const;
  void setPinId(schematic::LocalPinID id);

  PinType pinType() const;
  void setPinType(PinType type);

  Direction pinDirection() const;
  void setPinDirection(Direction direction);

  const std::string &name() const;
  void setName(const std::string &name);

  schematic::Rectangle &geometry();
  const schematic::Rectangle &geometry() const;

  // Combine component_id and pin_id to globally identify the pin within the circuit.
  // schematic::GlobalPinID globalPinId() const;
};
