#include "attr_argument.hpp"
#include <stdexcept>
#include "core/math/bitmanip/mask.hpp"

int pepp::tc::Argument::type() const { return TYPE; }

pepp::tc::Argument::Argument(asmb::Operand operand) : operand(operand) {}

std::string pepp::tc::Argument::string(bits::NumericEscapes numeric) const { return to_string(operand, numeric); }

u64 pepp::tc::Argument::immediate_value() const {
  const auto *immediate = std::get_if<asmb::Immediate>(&operand);
  if (!immediate) throw std::logic_error("Argument is not an immediate");
  return immediate->value & bits::mask(immediate->size);
}
