#include "attr_argument.hpp"
#include <stdexcept>
#include "core/math/bitmanip/mask.hpp"

int pepp::tc::Argument::type() const { return TYPE; }

pepp::tc::Argument::Argument(std::optional<Operand> operand) : operand(operand) {}

std::string pepp::tc::Argument::string() const { return operand ? to_string(*operand) : std::string{}; }

u64 pepp::tc::Argument::immediate_value() const {
  const auto *immediate = operand ? std::get_if<Immediate>(&*operand) : nullptr;
  if (!immediate) throw std::logic_error("Argument is not an immediate");
  return immediate->value & bits::mask(immediate->size);
}
