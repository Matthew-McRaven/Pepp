#include "customgate.hpp"

#include <QDebug>
#include <QFile>

#include "svgdom/SvgDocument.hpp"
#include "svgdom/SvgLineElement.hpp"

QString CustomGate::sourceGate() const noexcept { return _sourceGate; }

void CustomGate::setSourceGate(const QString &source) {
  _pins.clear();
  if (_sourceGate != source) {
    _sourceGate = source;
    //  Qrc format is different for Qml and c++. Since Qml is passing
    //  in value, need to convert to c++ syntax.
    if (_sourceGate.startsWith("qrc", Qt::CaseInsensitive)) _sourceGate.remove(0, 3);
    if (_sourceGate.endsWith(".svg", Qt::CaseInsensitive)) _sourceGate.chop(4);
    emit gateTypeChanged();
  }
}

bool CustomGate::hasPins() const noexcept { return !_pins.isEmpty(); }
void CustomGate::addPin(const BluePrintConstants::PinDirection side, const uint16_t index) {
  _pins.append({side, index});
  emit pinsChanged();
}

bool CustomGate::createCustomGate(const QString &fileName) const {
  if (_sourceGate.isEmpty() /*|| _pins.isEmpty()*/) {
    qDebug() << "Source gate not set";
    return false;
  }

  QFile file(_sourceGate);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    qWarning() << "Could not open file:" << _sourceGate << ". " << file.errorString();
    return false;
  }

  QString data = file.readAll();

  SvgDocument custom;
  custom.fromXml(data.toStdString());

  //  Height is 12 units high on screen. Scale to Svg height
  const double vLineDelta = custom.documentElement().height().value / 12.0;

  //  Get pins group
  auto *group = custom.getElementById("pins"s);
  if (group == nullptr) {
    qDebug() << "Pins element is missing.";
    return false;

  } else {
    group->setAttribute("stroke", "black");
    group->setAttribute("stroke-width", ".5");

    //  Add logic to insert pins
    for (const auto &pin : _pins) {
      switch (pin.side) {
      case BluePrintConstants::PinDirection::Right: {
        const auto e = group->createElementAs<SvgLineElement>(SvgType::Type::SvgLineElement);
        e->setX1(0);
        e->setX2(10);
        const double y = pin.index * vLineDelta;
        e->setY1(y);
        e->setY2(y);

        break;
      }
      case BluePrintConstants::PinDirection::Left: {
        const auto e = group->createElementAs<SvgLineElement>(SvgType::Type::SvgLineElement);
        e->setX1(40);
        e->setX2(48);
        const double y = pin.index * vLineDelta;
        e->setY1(y);
        e->setY2(y);

        break;
      }
      default:
        //  top, bottom, and invalid are ignored.
        break;
      }
    }
  }

  custom.saveAs(fileName.toStdString());

  return true;
}