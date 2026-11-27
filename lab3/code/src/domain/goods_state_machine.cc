// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/domain/goods_state_machine.h"

namespace secondhand {

ServiceResult<GoodsStatus> GoodsStateMachine::Transition(
    GoodsStatus current,
    GoodsEvent event,
    std::optional<GoodsStatus> restore_target) {
  // REQ-007 & REQ-008: COMPLETED is a strict terminal state.
  if (current == GoodsStatus::kCompleted) {
    return ServiceResult<GoodsStatus>::Failure(
        "交易已完成是终点状态，不可改回，请使用“复制再卖”创建新商品");
  }

  switch (event) {
    case GoodsEvent::kSubmitReview:
      if (current == GoodsStatus::kDraft ||
          current == GoodsStatus::kTakenDown) {
        return ServiceResult<GoodsStatus>::Success(GoodsStatus::kPendingReview);
      }
      return ServiceResult<GoodsStatus>::Failure(
          "仅草稿或已下架商品可提交审核（当前状态：" +
          ToDisplayString(current) + "）");

    case GoodsEvent::kApprove:
      if (current == GoodsStatus::kPendingReview) {
        return ServiceResult<GoodsStatus>::Success(GoodsStatus::kPublished);
      }
      return ServiceResult<GoodsStatus>::Failure(
          "仅待审核商品允许审核通过（已下架商品须重新提交审核）");

    case GoodsEvent::kReject:
      if (current == GoodsStatus::kPendingReview) {
        return ServiceResult<GoodsStatus>::Success(GoodsStatus::kDraft);
      }
      return ServiceResult<GoodsStatus>::Failure("仅待审核商品可执行审核驳回");

    case GoodsEvent::kReserve:
      if (current == GoodsStatus::kPublished) {
        return ServiceResult<GoodsStatus>::Success(GoodsStatus::kReserved);
      }
      return ServiceResult<GoodsStatus>::Failure(
          "仅已发布商品可被预约（当前状态：" + ToDisplayString(current) + "）");

    case GoodsEvent::kReleaseReservation:
      if (current == GoodsStatus::kReserved) {
        return ServiceResult<GoodsStatus>::Success(GoodsStatus::kPublished);
      }
      return ServiceResult<GoodsStatus>::Failure("仅已预约商品可释放回已发布");

    case GoodsEvent::kComplete:
      if (current == GoodsStatus::kReserved) {
        return ServiceResult<GoodsStatus>::Success(GoodsStatus::kCompleted);
      }
      return ServiceResult<GoodsStatus>::Failure("仅已预约商品可流转至交易完成");

    case GoodsEvent::kTakeDown:
      if (current == GoodsStatus::kReserved) {
        return ServiceResult<GoodsStatus>::Failure(
            "商品处于已预约期间禁止直接下架，请先取消预约或由卖家拒绝");
      }
      if (current == GoodsStatus::kPublished) {
        return ServiceResult<GoodsStatus>::Success(GoodsStatus::kTakenDown);
      }
      return ServiceResult<GoodsStatus>::Failure(
          "仅已发布商品可执行下架（当前状态：" + ToDisplayString(current) + "）");

    case GoodsEvent::kBanAutoTakeDown:
      // REQ-005: Ban takes down saleable (PUBLISHED) goods, never RESERVED goods.
      if (current == GoodsStatus::kPublished ||
          current == GoodsStatus::kPendingReview) {
        return ServiceResult<GoodsStatus>::Success(GoodsStatus::kTakenDown);
      }
      return ServiceResult<GoodsStatus>::Failure(
          "封号不强制下架当前状态的商品：" + ToDisplayString(current));

    case GoodsEvent::kMarkViolation:
      if (current == GoodsStatus::kPublished ||
          current == GoodsStatus::kReserved ||
          current == GoodsStatus::kPendingReview ||
          current == GoodsStatus::kTakenDown) {
        return ServiceResult<GoodsStatus>::Success(GoodsStatus::kViolation);
      }
      return ServiceResult<GoodsStatus>::Failure(
          "当前状态不可判违规：" + ToDisplayString(current));

    case GoodsEvent::kAppealRestore:
      // REQ-016: Approved appeal restores VIOLATION to TAKEN_DOWN (not PUBLISHED).
      if (current == GoodsStatus::kViolation) {
        return ServiceResult<GoodsStatus>::Success(GoodsStatus::kTakenDown);
      }
      return ServiceResult<GoodsStatus>::Failure("仅违规商品可通过申诉恢复为已下架");

    case GoodsEvent::kAdminRevokeRestore:
      // REQ-031: Admin revocation restores pre-operation state recorded in log.
      if (current == GoodsStatus::kViolation ||
          current == GoodsStatus::kTakenDown) {
        if (!restore_target.has_value()) {
          return ServiceResult<GoodsStatus>::Failure("缺少操作前状态，无法撤回");
        }
        return ServiceResult<GoodsStatus>::Success(*restore_target);
      }
      return ServiceResult<GoodsStatus>::Failure("当前商品状态不支持撤回恢复");
  }

  return ServiceResult<GoodsStatus>::Failure("未知的状态转换事件");
}

bool GoodsStateMachine::CanTransition(GoodsStatus current, GoodsEvent event) {
  return Transition(current, event, GoodsStatus::kTakenDown).ok;
}

}  // namespace secondhand
