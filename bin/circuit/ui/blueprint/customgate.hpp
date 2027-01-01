#pragma once

#include <QList>
#include <QObject>
#include <QtQml/qqmlregistration.h> // Required header for QML_ELEMENT

/*  CustomGate takes a library gate (e.g., AND) and allows user to add
 *  input and output pins. When pin addition is complete, the complete
 *  image (gate and its pins) is output as a file using createCustomGate.
 */

#include "blueprintconstants.hpp"

class CustomGate : public QObject {
  Q_OBJECT
  QML_ELEMENT

public:
  // enum class PinSide { invalid = 0, top, bottom, left, right };

private:
  struct Pin {
    BluePrintConstants::PinDirection side = BluePrintConstants::PinDirection::Left;
    uint16_t index = 0;
  };

  QString _sourceGate;
  QList<Pin> _pins;

  Q_PROPERTY(QString sourceGate READ sourceGate WRITE setSourceGate NOTIFY gateTypeChanged);
  Q_PROPERTY(bool hasPins READ hasPins NOTIFY pinsChanged);
  // Q_PROPERTY(QQmlListProperty<Pins> pins READ pin);

public:
  QString sourceGate() const noexcept;
  void setSourceGate(const QString &source);

  bool hasPins() const noexcept;
  Q_INVOKABLE void addPin(const BluePrintConstants::PinDirection side, const uint16_t index);

  Q_INVOKABLE bool createCustomGate(const QString &source) const;

signals:
  void gateTypeChanged();
  void pinsChanged();
};
