#include "SvgLineElement.hpp"

//	Standard library
#include <string>
using namespace std::string_literals;

/*
From w3.org: https://www.w3.org/TR/SVG2/shapes.html#LineElement

An SvgLineElement object represents a ‘line’ element defines a line segment
that starts at one point and ends at another. The SvgLineElement interface
also contains miscellaneous utility methods, such as data type object
factory methods.
*/

//	Public interface
SvgLineElement::SvgLineElement() : Cloneable<SvgLineElement, SvgElement>() {}

SvgLineElement::SvgLineElement(const std::string &xmlName) : SvgLineElement() {
  //  Value is not valid for rectangle element
  SvgElement::setXmlName(xmlName);
}

//  Derived class accessors
SvgType::Type SvgLineElement::elementType() const { return TYPE; }

//  Value is not valid for a rectangle
const std::string &SvgLineElement::value() const {
  static std::string empty{};
  return empty;
};
void SvgLineElement::setValue(const std::string &value) {};

//  Dimension accessors
SvgUnitValue SvgLineElement::x1() const { return _x1; }
void SvgLineElement::setX1(double x) { _x1.value = x; }
void SvgLineElement::setX1(const std::string_view sv) { _x1.fromString(sv); }
SvgUnitValue SvgLineElement::y1() const { return _y1; }
void SvgLineElement::setY1(double y) { _y1.value = y; }
void SvgLineElement::setY1(const std::string_view sv) { _y1.fromString(sv); }

SvgUnitValue SvgLineElement::x2() const { return _x2; }
void SvgLineElement::setX2(double x) { _x2.value = x; }
void SvgLineElement::setX2(const std::string_view sv) { _x2.fromString(sv); }
SvgUnitValue SvgLineElement::y2() const { return _y2; }
void SvgLineElement::setY2(double y) { _y2.value = y; }
void SvgLineElement::setY2(const std::string_view sv) { _y2.fromString(sv); }

void SvgLineElement::toXml(SvgRope &output) const {
  //  Hard coded attribute. Spelling is case specific.
  output.push_back("<line");

  //  Output changeable headers
  attributeXml(output);

  //  No child elements, add end tag
  //  Value is not valid for rectangle element
  if (SvgElement::children().empty() /*&& SvgElement::value().empty()*/) {
    output.push_back(" />");
    return;
  }
  output.push_back(">");

  for (const auto &element : SvgElement::children()) {
    element->toXml(output);
  }
  //  When child elements, add closing element
  output.push_back("</line>");
}

bool SvgLineElement::setAttribute(const std::string &key, const std::string &value) {
  if (key == "x1"s) {
    return _x1.fromString(value);
  }
  if (key == "y1"s) {
    return _y1.fromString(value);
  }
  if (key == "x2"s) {
    return _x2.fromString(value);
  }
  if (key == "y2"s) {
    return _y2.fromString(value);
  }

  //  Let base class handle remaining elements
  return SvgElement::setAttribute(key, value);
}

bool SvgLineElement::attributeXml(SvgRope &output) const {
  //  Get parent attributes first
  bool hasAttributes = SvgElement::attributeXml(output);

  //  Go through derived class elements
  if (!_x1.empty()) {
    hasAttributes = true;
    std::string buffer = fmt::format(" x1=\"{}\"", _x1.toString());
    output.push_back(std::move(buffer));
  }
  if (!_y1.empty()) {
    hasAttributes = true;
    std::string buffer = fmt::format(" y1=\"{}\"", _y1.toString());
    output.push_back(std::move(buffer));
  }
  if (!_x2.empty()) {
    hasAttributes = true;
    std::string buffer = fmt::format(" x2=\"{}\"", _x2.toString());
    output.push_back(std::move(buffer));
  }
  if (!_y2.empty()) {
    hasAttributes = true;
    std::string buffer = fmt::format(" y2=\"{}\"", _y2.toString());
    output.push_back(std::move(buffer));
  }

  return hasAttributes;
}