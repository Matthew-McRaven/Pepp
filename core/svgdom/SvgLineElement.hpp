#pragma once

#include <string>

#include "SvgElement.hpp"
#include "utility_p.hpp"

class SvgLineElement final : public Cloneable<SvgLineElement, SvgElement> {
  SvgUnitValue _x1; //  Horizontal start
  SvgUnitValue _x2; //  Horizontal end
  SvgUnitValue _y1; //  Vertical start
  SvgUnitValue _y2; //  Vertical end

public:
  static constexpr SvgType::Type TYPE = SvgType::Type::SvgLineElement;

  SvgLineElement();
  explicit SvgLineElement(const std::string &name);
  ~SvgLineElement() = default;
  // Allo copy and move
  SvgLineElement(const SvgLineElement &) = default;
  SvgLineElement &operator=(const SvgLineElement &) = default;
  SvgLineElement(SvgLineElement &&) noexcept = default;
  SvgLineElement &operator=(SvgLineElement &&) noexcept = default;

  //	User access functions
  SvgType::Type elementType() const override;

  //  Value does not apply to SvgLine
  const std::string &value() const override;
  void setValue(const std::string &value) override;

  //  Values can be changed, but not units of measure (yet)
  //  Start point for line
  SvgUnitValue x1() const;
  void setX1(double x1 = 0);
  void setX1(const std::string_view sv);
  SvgUnitValue y1() const;
  void setY1(double y1 = 0);
  void setY1(const std::string_view sv);

  //  End point for line
  SvgUnitValue x2() const;
  void setX2(double x2 = 0);
  void setX2(const std::string_view sv);
  SvgUnitValue y2() const;
  void setY2(double y1 = 0);
  void setY2(const std::string_view sv);

  void toXml(SvgRope &output) const override;
  bool setAttribute(const std::string &key, const std::string &value) override;
  bool attributeXml(SvgRope &output) const override;
};
