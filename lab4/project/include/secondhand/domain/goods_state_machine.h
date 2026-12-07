// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_DOMAIN_GOODS_STATE_MACHINE_H_
#define SECONDHAND_DOMAIN_GOODS_STATE_MACHINE_H_

#include <optional>
#include <string>

#include "secondhand/domain/entities.h"
#include "secondhand/domain/enums.h"

namespace secondhand {

// Centralizes all GoodsStatus transitions per UML state diagram (REQ-007, REQ-008,
// REQ-016, REQ-005, REQ-031). Services MUST NOT mutate Goods::status ad hoc.
class GoodsStateMachine {
 public:
  // Computes the next state for (current, event). For kAdminRevokeRestore,
  // restore_target specifies the pre-operation status saved in OperationLog.
  static ServiceResult<GoodsStatus> Transition(
      GoodsStatus current,
      GoodsEvent event,
      std::optional<GoodsStatus> restore_target = std::nullopt);

  // Helper returning whether a transition is permitted without error detail.
  static bool CanTransition(GoodsStatus current, GoodsEvent event);
};

}  // namespace secondhand

#endif  // SECONDHAND_DOMAIN_GOODS_STATE_MACHINE_H_
