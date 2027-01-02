#include "rv_instruction_list.hpp"
#include "core/math/bitmanip/enums.hpp"

static_assert(bits::in_enum_order(riscv::RV_OP_INFO, &riscv::RvOpInfo::op), "RV_OP_INFO rows must be in RvOp order");
static_assert(riscv::RV_OP_INFO.size() == static_cast<std::size_t>(RvOp::COUNT),
              "every RvOp needs a row in RV_OP_INFO");