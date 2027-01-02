#pragma once

#include <QObject>
#include <QtQmlIntegration>
#include "core/ds/linenumbers.hpp"
namespace pepp {
class LineNumbers : public QObject {
  Q_OBJECT
  QML_UNCREATABLE("Only createable in C++")
public:
  explicit LineNumbers(bts::Line2Address l2a, QObject *parent = nullptr);
  bts::Line2Address l2a;
};
} // namespace pepp
