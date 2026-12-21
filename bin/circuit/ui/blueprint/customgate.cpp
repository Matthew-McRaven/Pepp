#include "customgate.hpp"

#include "svgdom/SvgDocument.hpp"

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
void CustomGate::addPin(const PinSide side, const uint16_t index) {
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

  //  Get pins group
  auto *group = custom.getElementById("pins"s);
  if (group == nullptr) return false;

  //  Add logic to insert pins

  custom.saveAs(fileName.toStdString());

  return true;
}