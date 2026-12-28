#include "pin.hpp"

//  C++ standard library
#include <ranges>

Pin::Pin(const std::string &name) : _name(name) {}

schematic::LocalPinID Pin::pinId() const { return _pinId; }
void Pin::setPinId(schematic::LocalPinID id) { _pinId = id; }

Pin::PinType Pin::pinType() const { return _type; }
void Pin::setPinType(Pin::PinType type) { _type = type; }

Direction Pin::pinDirection() const { return _side; }
void Pin::setPinDirection(Direction direction) { _side = direction; }

const std::string &Pin::name() const { return _name; }
void Pin::setName(const std::string &name) { _name = name; }

schematic::Rectangle &Pin::geometry() { return _geometry; }
const schematic::Rectangle &Pin::geometry() const { return _geometry; };
