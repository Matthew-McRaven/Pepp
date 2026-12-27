#include "micro_line_numbers.hpp"

pepp::LineNumbers::LineNumbers(bts::Line2Address l2a, QObject *parent) : QObject(parent), l2a(l2a) {}
