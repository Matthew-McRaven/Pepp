#include <catch.hpp>

#include <iostream>
using namespace std::string_literals;

#include "svgdom/SvgLineElement.hpp"

TEST_CASE("SvgLineElement tests", "[scope:core][scope:core.svgdom.svglineelement][kind:unit]") {
  //  Test that SvgLineElement class perform correctly

  // std::cout << "From SvgLineElement" << std::endl;
  SvgLineElement e;
  CHECK(e.elementType() == SvgType::Type::SvgLineElement);

  //  In SvgLineElement
  CHECK(e.x1().toString() == ""s);
  CHECK(e.y1().toString() == ""s);
  CHECK(e.x2().toString() == ""s);
  CHECK(e.y2().toString() == ""s);

  //  Inherited from parent
  e.setXmlName("Name1"s);
  CHECK(e.xmlName() == "Name1"s);
  CHECK(e.x().toString() == ""s);
  CHECK(e.y().toString() == ""s);
  CHECK(e.width().toString() == ""s);
  CHECK(e.height().toString() == ""s);

  SvgLineElement e2("Name2"s);
  CHECK(e2.elementType() == SvgType::Type::SvgLineElement);
  CHECK(e2.xmlName() == "Name2"s);

  //  Getter/setters
  //  In parent
  e.setX(1);
  CHECK(e.x().toString() == SvgUnitValue(1).toString());
  e.setX("10%"s);
  CHECK(e.x().toString() == "10%"s);
  e.setY(2);
  CHECK(e.y().toString() == SvgUnitValue(2).toString());
  e.setY("20mm"s);
  CHECK(e.y().toString() == "20mm"s);
  e.setWidth(3);
  CHECK(e.width().toString() == SvgUnitValue(3).toString());
  e.setWidth(-3);
  CHECK(e.width().toString() == SvgUnitValue(0).toString());
  e.setWidth("30in"s);
  CHECK(e.width().toString() == "30in"s);
  e.setHeight(4);
  CHECK(e.height().toString() == SvgUnitValue(4).toString());
  e.setHeight(-4);
  CHECK(e.height().toString() == SvgUnitValue(0).toString());
  e.setHeight("40px"s);
  CHECK(e.height().toString() == "40px"s);
  e.attributes().add("n1"s, "v1"s);
  CHECK(e.attributes().write() == " n1=\"v1\""s);

  //  In SvgLineElement class
  e.setX1(5);
  CHECK(e.x1().toString() == SvgUnitValue(5).toString());
  e.setX1("50%"s);
  CHECK(e.x1().toString() == "50%"s);

  e.setY1(6);
  CHECK(e.y1().toString() == SvgUnitValue(6).toString());
  e.setY1("60%"s);
  CHECK(e.y1().toString() == "60%"s);

  e.setX2(11.1);
  CHECK(e.x2().toString() == SvgUnitValue(11.1).toString());
  e.setX2("99%"s);
  CHECK(e.x2().toString() == "99%"s);

  e.setY2(12.2);
  CHECK(e.y2().toString() == SvgUnitValue(12.2).toString());
  e.setY2("200%"s);
  CHECK(e.y2().toString() == "200%"s);

  //  Update e2
  e2.setX1(50);
  e2.setY1(60);
  e2.setX2(150);
  e2.setY2(160);

  SvgRope data;
  e2.toXml(data);
  CHECK(data.toString() == "<line x1=\"50\" y1=\"60\" x2=\"150\" y2=\"160\" />"s);
}