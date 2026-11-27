// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/service/governance_service.h"

#include <string>
#include <vector>

#include "secondhand/domain/goods_state_machine.h"

namespace secondhand {

namespace {

constexpr int64_t k7DaysSeconds = 7 * 86400;

}  // namespace

// ==================== AuditService ====================

AuditService::AuditService(Database* db,
                           GoodsRepository* goods_repo,
                           ReservationRepository* reservation_repo,
                           ReportRepository* report_repo,
                           PenaltyRepository* penalty_repo,
                           UserRepository* user_repo,
                           PermissionService* permission_service,
                           LogService* log_service,
                           NotificationService* notification_service,
                           Clock* clock)
    : db_(db),
      goods_repo_(goods_repo),
      reservation_repo_(reservation_repo),
      report_repo_(report_repo),
      penalty_repo_(penalty_repo),
      user_repo_(user_repo),
      permission_service_(permission_service),
      log_service_(log_service),
      notification_service_(notification_service),
      clock_(clock) {}

ServiceResult<Goods> AuditService::ReviewGoods(const User& admin,
                                               int64_t goods_id,
                                               bool approve,
                                               const std::string& opinion,
                                               const std::string& source_ip) {
  auto perm = permission_service_->RequireAdmin(admin, "商品审核", "GOODS",
                                                goods_id, source_ip);
  if (!perm.ok) {
    return ServiceResult<Goods>::Failure(perm.message);
  }
  if (!approve && opinion.empty()) {
    return ServiceResult<Goods>::Failure("审核驳回必须填写审核意见（REQ-022）");
  }
  auto goods_opt = goods_repo_->FindById(goods_id);
  if (!goods_opt.has_value()) {
    return ServiceResult<Goods>::Failure("商品不存在");
  }
  auto next = GoodsStateMachine::Transition(
      goods_opt->status, approve ? GoodsEvent::kApprove : GoodsEvent::kReject);
  if (!next.ok || !next.data.has_value()) {
    return ServiceResult<Goods>::Failure(next.message);
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Goods>::Failure("事务开启失败：" + err);
  }
  const int64_t now = clock_->NowEpochSeconds();
  const int64_t pub_ts = approve ? now : -1;
  if (!goods_repo_->UpdateStatusAndOpinion(goods_id, *next.data, opinion,
                                           pub_ts)) {
    return ServiceResult<Goods>::Failure("更新商品审核状态失败");
  }
  log_service_->RecordOperation(
      admin.id, "管理员", "GOODS", goods_id, approve ? "审核通过" : "审核驳回",
      ToDbString(goods_opt->status), ToDbString(*next.data),
      opinion.empty() ? "审核通过" : opinion, "", source_ip);
  notification_service_->Send(
      goods_opt->seller_id, "审核通知",
      "您的商品《" + goods_opt->title + "》" +
          (approve ? "已审核通过并上架" : ("审核未通过，已退回草稿，意见：" + opinion)));
  if (!tx.Commit(&err)) {
    return ServiceResult<Goods>::Failure("事务提交失败：" + err);
  }
  return ServiceResult<Goods>::Success(
      *goods_repo_->FindById(goods_id),
      approve ? "审核通过，商品已上架" : "已驳回并退回草稿");
}

ServiceResult<Goods> AuditService::MarkGoodsViolation(
    const User& admin,
    int64_t goods_id,
    const std::string& reason,
    const std::string& internal_note,
    const std::string& source_ip) {
  auto perm = permission_service_->RequireAdmin(admin, "判定商品违规", "GOODS",
                                                goods_id, source_ip);
  if (!perm.ok) {
    return ServiceResult<Goods>::Failure(perm.message);
  }
  if (reason.empty()) {
    return ServiceResult<Goods>::Failure("判违规必须填写理由（REQ-016）");
  }
  auto goods_opt = goods_repo_->FindById(goods_id);
  if (!goods_opt.has_value()) {
    return ServiceResult<Goods>::Failure("商品不存在");
  }
  auto next = GoodsStateMachine::Transition(goods_opt->status,
                                            GoodsEvent::kMarkViolation);
  if (!next.ok || !next.data.has_value()) {
    return ServiceResult<Goods>::Failure(next.message);
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Goods>::Failure("事务开启失败：" + err);
  }
  const int64_t now = clock_->NowEpochSeconds();
  if (!goods_repo_->UpdateStatusAndOpinion(goods_id, *next.data, reason)) {
    return ServiceResult<Goods>::Failure("更新商品违规状态失败");
  }

  // REQ-016 & REQ-020: Atomically terminate active reservation on this goods.
  auto active_res = reservation_repo_->FindActiveByGoodsId(goods_id);
  if (active_res.has_value()) {
    reservation_repo_->MarkCancelled(
        active_res->id, ReservationStatus::kTerminatedViolation, admin.id, now,
        "商品被判违规：" + reason);
    log_service_->RecordOperation(
        admin.id, "管理员", "RESERVATION", active_res->id, "因商品违规终止预约",
        ToDbString(active_res->status), "TERMINATED_VIOLATION", reason,
        internal_note, source_ip);
    notification_service_->Send(
        active_res->buyer_id, "违规通知",
        "您预约的商品《" + goods_opt->title +
            "》被管理员判定违规，预约已自动终止（不算成交），理由：" + reason);
  }

  user_repo_->IncrementViolationCount(goods_opt->seller_id);
  Penalty pen;
  pen.user_id = goods_opt->seller_id;
  pen.type = PenaltyType::kWarning;
  pen.reason = "商品#" + std::to_string(goods_id) + "判违规：" + reason;
  pen.operator_id = admin.id;
  pen.created_at = now;
  penalty_repo_->Insert(pen);

  // Revocable within 7 days (REQ-031).
  log_service_->RecordOperation(
      admin.id, "管理员", "GOODS", goods_id, "管理员判违规",
      ToDbString(goods_opt->status), "VIOLATION", reason, internal_note,
      source_ip, true);
  notification_service_->Send(
      goods_opt->seller_id, "违规通知",
      "您的商品《" + goods_opt->title + "》已被判定违规并记违规一次，理由：" +
          reason + "（7天内可申诉一次）");

  if (!tx.Commit(&err)) {
    return ServiceResult<Goods>::Failure("事务提交失败：" + err);
  }
  return ServiceResult<Goods>::Success(*goods_repo_->FindById(goods_id),
                                       "已判违规，在途预约已联动终止");
}

ServiceResult<Report> AuditService::SubmitReport(const User& reporter,
                                                 const std::string& target_type,
                                                 int64_t target_id,
                                                 int64_t reservation_id,
                                                 const std::string& reason,
                                                 const std::string& description) {
  if (reporter.role == UserRole::kGuest ||
      reporter.status != AccountStatus::kActive) {
    return ServiceResult<Report>::Failure("请先登录正常账号后再提交举报");
  }
  const int64_t now = clock_->NowEpochSeconds();
  auto fresh_user = user_repo_->FindById(reporter.id);
  if (fresh_user.has_value() && fresh_user->IsReportBanned(now)) {
    return ServiceResult<Report>::Failure(
        "因多次恶意举报，您的举报功能已被停用至 " +
        FormatTimestamp(fresh_user->report_ban_until));
  }
  if (reason.empty()) {
    return ServiceResult<Report>::Failure("举报必须选择理由（REQ-022）");
  }

  Report rep;
  rep.reporter_id = reporter.id;
  rep.target_type = target_type;
  rep.target_id = target_id;
  rep.reservation_id = reservation_id;
  rep.reason = reason;
  rep.description = description;
  rep.status = ReportStatus::kPending;
  rep.created_at = now;

  auto inserted = report_repo_->Insert(rep);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ServiceResult<Report>::Failure("提交举报失败：" + inserted.message);
  }
  rep.id = *inserted.data;
  log_service_->RecordOperation(reporter.id, ToDisplayString(reporter.role),
                                "REPORT", rep.id, "提交举报", "", "PENDING",
                                reason + " " + description);
  return ServiceResult<Report>::Success(rep, "举报已提交，管理员将在 24 小时内响应");
}

ServiceResult<Report> AuditService::DisputeAutoCompletedReservation(
    const User& buyer,
    int64_t reservation_id,
    const std::string& description) {
  auto res_opt = reservation_repo_->FindById(reservation_id);
  if (!res_opt.has_value()) {
    return ServiceResult<Report>::Failure("预约记录不存在");
  }
  auto own = permission_service_->RequireOwnership(
      buyer, res_opt->buyer_id, "发起交易异议", "RESERVATION", reservation_id,
      "这是别人的预约，你只能对自己的订单发起异议");
  if (!own.ok) {
    return ServiceResult<Report>::Failure(own.message);
  }
  if (res_opt->status != ReservationStatus::kCompleted) {
    return ServiceResult<Report>::Failure("仅已完成订单可发起交易异议");
  }
  if ((clock_->NowEpochSeconds() - res_opt->completed_at) > k7DaysSeconds) {
    return ServiceResult<Report>::Failure("已超过完成后的 7 天异议期限（REQ-012）");
  }
  return SubmitReport(buyer, "RESERVATION", res_opt->goods_id, reservation_id,
                      "交易异议", description);
}

ServiceResult<Report> AuditService::HandleReport(
    const User& admin,
    int64_t report_id,
    ReportStatus decision,
    const std::string& result_reason,
    const std::string& internal_note,
    const std::string& source_ip) {
  auto perm = permission_service_->RequireAdmin(admin, "处理举报", "REPORT",
                                                report_id, source_ip);
  if (!perm.ok) {
    return ServiceResult<Report>::Failure(perm.message);
  }
  if (decision == ReportStatus::kPending) {
    return ServiceResult<Report>::Failure("请选择处理结果（不受理/警告/判违规）");
  }
  if (result_reason.empty()) {
    return ServiceResult<Report>::Failure("处理举报必须写明处理原因");
  }
  auto rep_opt = report_repo_->FindById(report_id);
  if (!rep_opt.has_value()) {
    return ServiceResult<Report>::Failure("举报记录不存在");
  }
  if (rep_opt->status != ReportStatus::kPending) {
    return ServiceResult<Report>::Failure("该举报已处理完成");
  }

  const int64_t now = clock_->NowEpochSeconds();
  if (decision == ReportStatus::kViolated &&
      (rep_opt->target_type == "GOODS" || rep_opt->target_type == "RESERVATION")) {
    auto v_res = MarkGoodsViolation(admin, rep_opt->target_id, result_reason,
                                    internal_note, source_ip);
    if (!v_res.ok) {
      return ServiceResult<Report>::Failure(v_res.message);
    }
    report_repo_->UpdateHandled(report_id, decision, admin.id, now,
                                result_reason);
  } else {
    ScopedTransaction tx(db_);
    std::string err;
    if (!tx.Begin(&err)) {
      return ServiceResult<Report>::Failure("事务开启失败：" + err);
    }
    report_repo_->UpdateHandled(report_id, decision, admin.id, now,
                                result_reason);
    if (decision == ReportStatus::kWarned) {
      int64_t target_user_id = rep_opt->target_id;
      if (rep_opt->target_type == "GOODS" ||
          rep_opt->target_type == "RESERVATION") {
        auto g = goods_repo_->FindById(rep_opt->target_id);
        if (g.has_value()) target_user_id = g->seller_id;
      }
      user_repo_->IncrementViolationCount(target_user_id);
      Penalty pen;
      pen.user_id = target_user_id;
      pen.type = PenaltyType::kWarning;
      pen.reason = "举报#" + std::to_string(report_id) + "警告：" + result_reason;
      pen.operator_id = admin.id;
      pen.created_at = now;
      penalty_repo_->Insert(pen);
      notification_service_->Send(
          target_user_id, "处罚通知",
          "管理员已根据举报向您发出一次警告，原因：" + result_reason);
    } else if (decision == ReportStatus::kClosed) {
      // REQ-022: Malicious reporting governance (3 closed in 7 days -> warn; 4+ -> 7d ban).
      const int closed_count = report_repo_->CountClosedByReporterSince(
          rep_opt->reporter_id, now - k7DaysSeconds);
      if (closed_count == 3) {
        notification_service_->Send(
            rep_opt->reporter_id, "恶意举报提醒",
            "您 7 天内已有 3 次举报被判定不受理，请规范举报，再犯将停用举报功能 7 天");
      } else if (closed_count >= 4) {
        user_repo_->UpdateReportBanUntil(rep_opt->reporter_id,
                                         now + k7DaysSeconds);
        notification_service_->Send(
            rep_opt->reporter_id, "恶意举报处罚",
            "因 7 天内多次恶意举报，您的举报功能已停用 7 天");
      }
    }

    log_service_->RecordOperation(admin.id, "管理员", "REPORT", report_id,
                                  "处理举报", "PENDING", ToDbString(decision),
                                  result_reason, internal_note, source_ip);
    if (!tx.Commit(&err)) {
      return ServiceResult<Report>::Failure("提交事务失败：" + err);
    }
  }

  notification_service_->Send(
      rep_opt->reporter_id, "举报结果",
      "您的举报 #" + std::to_string(report_id) + " 已处理：" +
          ToDisplayString(decision) + "，原因：" + result_reason);
  return ServiceResult<Report>::Success(*report_repo_->FindById(report_id),
                                        "举报处理完成并已通知相关方");
}

std::vector<Report> AuditService::ListAllReports() const {
  return report_repo_->FindAll();
}

std::vector<Report> AuditService::ListReportsByReporter(
    int64_t reporter_id) const {
  return report_repo_->FindByReporter(reporter_id);
}

// ==================== PenaltyService ====================

PenaltyService::PenaltyService(Database* db,
                               UserRepository* user_repo,
                               GoodsRepository* goods_repo,
                               PenaltyRepository* penalty_repo,
                               AppealRepository* appeal_repo,
                               LogRepository* log_repo,
                               PermissionService* permission_service,
                               LogService* log_service,
                               NotificationService* notification_service,
                               Clock* clock)
    : db_(db),
      user_repo_(user_repo),
      goods_repo_(goods_repo),
      penalty_repo_(penalty_repo),
      appeal_repo_(appeal_repo),
      log_repo_(log_repo),
      permission_service_(permission_service),
      log_service_(log_service),
      notification_service_(notification_service),
      clock_(clock) {}

ServiceResult<Penalty> PenaltyService::IssuePenalty(
    const User& admin,
    int64_t target_user_id,
    PenaltyType type,
    const std::string& reason,
    const std::string& source_ip) {
  auto perm = permission_service_->RequireAdmin(admin, "执行处罚", "USER",
                                                target_user_id, source_ip);
  if (!perm.ok) {
    return ServiceResult<Penalty>::Failure(perm.message);
  }
  if (reason.empty()) {
    return ServiceResult<Penalty>::Failure("处罚必须填写原因");
  }
  auto target = user_repo_->FindById(target_user_id);
  if (!target.has_value()) {
    return ServiceResult<Penalty>::Failure("目标用户不存在");
  }
  if (target->role == UserRole::kAdmin) {
    return ServiceResult<Penalty>::Failure("不能处罚管理员账号");
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Penalty>::Failure("事务开启失败：" + err);
  }
  const int64_t now = clock_->NowEpochSeconds();
  Penalty pen;
  pen.user_id = target_user_id;
  pen.type = type;
  pen.reason = reason;
  pen.operator_id = admin.id;
  pen.created_at = now;
  auto inserted = penalty_repo_->Insert(pen);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ServiceResult<Penalty>::Failure("记录处罚失败：" + inserted.message);
  }
  pen.id = *inserted.data;
  user_repo_->IncrementViolationCount(target_user_id);

  int taken_down_count = 0;
  if (type == PenaltyType::kBan) {
    user_repo_->UpdateStatus(target_user_id, AccountStatus::kBanned);
    // REQ-005: Take down PUBLISHED/PENDING_REVIEW goods; keep RESERVED goods intact!
    for (const auto& g : goods_repo_->FindBySeller(target_user_id)) {
      auto next =
          GoodsStateMachine::Transition(g.status, GoodsEvent::kBanAutoTakeDown);
      if (next.ok && next.data.has_value()) {
        goods_repo_->UpdateStatusAndOpinion(g.id, *next.data,
                                            "卖家封号自动下架");
        taken_down_count += 1;
      }
    }
    log_service_->RecordOperation(
        admin.id, "管理员", "USER", target_user_id, "封号处罚", "ACTIVE",
        "BANNED",
        reason + "（自动下架在售商品 " + std::to_string(taken_down_count) +
            " 件，在途已预约商品保留）",
        "", source_ip);
    notification_service_->Send(
        target_user_id, "处罚通知",
        "您的账号已被封禁，在售商品已自动下架（已预约订单可完成当前单）。理由：" +
            reason);
  } else {
    log_service_->RecordOperation(admin.id, "管理员", "USER", target_user_id,
                                  "警告处罚", "ACTIVE", "ACTIVE", reason, "",
                                  source_ip);
    notification_service_->Send(target_user_id, "处罚通知",
                                "您收到一次违规警告（商品不受影响），理由：" +
                                    reason);
  }

  if (!tx.Commit(&err)) {
    return ServiceResult<Penalty>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<Penalty>::Success(
      pen, type == PenaltyType::kBan
               ? ("已封号并下架 " + std::to_string(taken_down_count) + " 件在售商品")
               : "已记一次警告");
}

ServiceResult<Appeal> PenaltyService::SubmitAppeal(const User& appellant,
                                                   int64_t penalty_id,
                                                   int64_t goods_id,
                                                   const std::string& reason) {
  if (reason.empty()) {
    return ServiceResult<Appeal>::Failure("申诉理由不能为空");
  }
  if (penalty_id <= 0 && goods_id <= 0) {
    return ServiceResult<Appeal>::Failure("必须指定申诉的处罚记录或违规商品");
  }
  const int64_t now = clock_->NowEpochSeconds();

  if (penalty_id > 0) {
    auto pen = penalty_repo_->FindById(penalty_id);
    if (!pen.has_value() || pen->user_id != appellant.id) {
      return ServiceResult<Appeal>::Failure("处罚记录不存在或不属于您");
    }
    if ((now - pen->created_at) > k7DaysSeconds) {
      return ServiceResult<Appeal>::Failure("已超过 7 天申诉期限（REQ-005）");
    }
    if (appeal_repo_->ExistsForPenalty(penalty_id)) {
      return ServiceResult<Appeal>::Failure("该处罚仅允许申诉一次（REQ-005）");
    }
  }
  if (goods_id > 0) {
    auto goods = goods_repo_->FindById(goods_id);
    if (!goods.has_value() || goods->seller_id != appellant.id ||
        goods->status != GoodsStatus::kViolation) {
      return ServiceResult<Appeal>::Failure("仅可对自己被判违规的商品发起申诉");
    }
    if (appeal_repo_->ExistsForGoods(goods_id)) {
      return ServiceResult<Appeal>::Failure("该违规商品仅允许申诉一次（REQ-016）");
    }
  }

  Appeal appeal;
  appeal.user_id = appellant.id;
  appeal.penalty_id = penalty_id;
  appeal.goods_id = goods_id;
  appeal.reason = reason;
  appeal.status = "PENDING";
  appeal.created_at = now;

  auto inserted = appeal_repo_->Insert(appeal);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ServiceResult<Appeal>::Failure("提交申诉失败：" + inserted.message);
  }
  appeal.id = *inserted.data;
  log_service_->RecordOperation(appellant.id, ToDisplayString(appellant.role),
                                "APPEAL", appeal.id, "提交申诉", "", "PENDING",
                                reason);
  return ServiceResult<Appeal>::Success(appeal, "申诉已提交，等待管理员复核");
}

ServiceResult<Appeal> PenaltyService::ReviewAppeal(
    const User& admin,
    int64_t appeal_id,
    bool approve,
    const std::string& review_note,
    const std::string& source_ip) {
  auto perm = permission_service_->RequireAdmin(admin, "复核申诉", "APPEAL",
                                                appeal_id, source_ip);
  if (!perm.ok) {
    return ServiceResult<Appeal>::Failure(perm.message);
  }
  auto app_opt = appeal_repo_->FindById(appeal_id);
  if (!app_opt.has_value() || app_opt->status != "PENDING") {
    return ServiceResult<Appeal>::Failure("申诉记录不存在或已复核");
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Appeal>::Failure("事务开启失败：" + err);
  }
  const int64_t now = clock_->NowEpochSeconds();
  const std::string next_status = approve ? "APPROVED" : "REJECTED";
  appeal_repo_->UpdateReview(appeal_id, next_status, admin.id, now);

  if (approve) {
    if (app_opt->penalty_id > 0) {
      auto pen = penalty_repo_->FindById(app_opt->penalty_id);
      if (pen.has_value() && pen->type == PenaltyType::kBan) {
        // REQ-005: Unban account; goods remain TAKEN_DOWN (must re-submit review).
        user_repo_->UpdateStatus(app_opt->user_id, AccountStatus::kActive);
        penalty_repo_->MarkRevoked(pen->id, now);
        log_service_->RecordOperation(admin.id, "管理员", "USER",
                                      app_opt->user_id, "申诉通过解封账号",
                                      "BANNED", "ACTIVE", review_note, "",
                                      source_ip);
      }
    }
    if (app_opt->goods_id > 0) {
      auto goods = goods_repo_->FindById(app_opt->goods_id);
      if (goods.has_value()) {
        // REQ-016: Approved goods violation appeal restores to TAKEN_DOWN (not PUBLISHED).
        auto next_g = GoodsStateMachine::Transition(goods->status,
                                                    GoodsEvent::kAppealRestore);
        if (next_g.ok && next_g.data.has_value()) {
          goods_repo_->UpdateStatusAndOpinion(goods->id, *next_g.data,
                                              "申诉通过恢复为已下架");
          log_service_->RecordOperation(admin.id, "管理员", "GOODS", goods->id,
                                        "违规申诉通过恢复已下架", "VIOLATION",
                                        "TAKEN_DOWN", review_note, "", source_ip);
        }
      }
    }
  } else {
    log_service_->RecordOperation(admin.id, "管理员", "APPEAL", appeal_id,
                                  "驳回申诉", "PENDING", "REJECTED",
                                  review_note, "", source_ip);
  }

  notification_service_->Send(
      app_opt->user_id, "申诉结果",
      "您的申诉 #" + std::to_string(appeal_id) +
          (approve ? " 已复核通过（解封/恢复为已下架，商品需重新提审）"
                   : (" 未通过，原因：" + review_note)));

  if (!tx.Commit(&err)) {
    return ServiceResult<Appeal>::Failure("事务提交失败：" + err);
  }
  return ServiceResult<Appeal>::Success(*appeal_repo_->FindById(appeal_id),
                                        approve ? "申诉已通过" : "申诉已驳回");
}

ServiceResult<void> PenaltyService::RevokeAdminOperation(
    const User& admin,
    int64_t log_id,
    const std::string& reason,
    const std::string& source_ip) {
  auto perm = permission_service_->RequireAdmin(admin, "撤回误操作", "LOG",
                                                log_id, source_ip);
  if (!perm.ok) return perm;
  if (reason.empty()) {
    return ServiceResult<void>::Failure("撤回误操作必须填写原因");
  }
  auto log_opt = log_repo_->FindById(log_id);
  if (!log_opt.has_value()) {
    return ServiceResult<void>::Failure("操作日志不存在");
  }
  if (log_opt->revoke_deadline <= 0) {
    return ServiceResult<void>::Failure("该条日志不属于可撤回的下架/判违规操作");
  }
  if (log_opt->revoked_at > 0) {
    return ServiceResult<void>::Failure("该操作已被撤回，不可重复撤回");
  }
  const int64_t now = clock_->NowEpochSeconds();
  if (now > log_opt->revoke_deadline) {
    return ServiceResult<void>::Failure(
        "已超过 7 天可撤回期限，请引导卖家走申诉流程（REQ-031）");
  }
  if (log_opt->target_type != "GOODS") {
    return ServiceResult<void>::Failure("仅支持对商品下架/判违规日志执行撤回");
  }

  auto goods_opt = goods_repo_->FindById(log_opt->target_id);
  if (!goods_opt.has_value()) {
    return ServiceResult<void>::Failure("目标商品不存在");
  }
  const GoodsStatus prev_status = ParseGoodsStatus(log_opt->before_state);
  // If previously RESERVED, active reservation was already terminated, so restore to TAKEN_DOWN
  // or PUBLISHED safely; otherwise restore exact pre-operation status per REQ-031.
  const GoodsStatus safe_target =
      (prev_status == GoodsStatus::kReserved) ? GoodsStatus::kTakenDown : prev_status;
  auto next = GoodsStateMachine::Transition(
      goods_opt->status, GoodsEvent::kAdminRevokeRestore, safe_target);
  if (!next.ok || !next.data.has_value()) {
    return ServiceResult<void>::Failure(next.message);
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<void>::Failure("事务开启失败：" + err);
  }
  goods_repo_->UpdateStatusAndOpinion(goods_opt->id, *next.data,
                                      "管理员撤回误操作：" + reason);
  log_repo_->MarkRevoked(log_id, now);
  log_service_->RecordOperation(
      admin.id, "管理员", "GOODS", goods_opt->id, "撤回管理员误操作",
      ToDbString(goods_opt->status), ToDbString(*next.data),
      "撤回日志#" + std::to_string(log_id) + "：" + reason, "", source_ip);
  notification_service_->Send(
      goods_opt->seller_id, "系统通知",
      "管理员已撤回对商品《" + goods_opt->title + "》的误操作，状态已恢复为：" +
          ToDisplayString(*next.data));

  if (!tx.Commit(&err)) {
    return ServiceResult<void>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<void>::Success("误操作已撤回，商品恢复为：" +
                                      ToDisplayString(*next.data));
}

std::vector<Penalty> PenaltyService::ListAllPenalties() const {
  return penalty_repo_->FindAll();
}

std::vector<Penalty> PenaltyService::ListPenaltiesByUser(int64_t user_id) const {
  return penalty_repo_->FindByUser(user_id);
}

std::vector<Appeal> PenaltyService::ListAllAppeals() const {
  return appeal_repo_->FindAll();
}

std::vector<Appeal> PenaltyService::ListAppealsByUser(int64_t user_id) const {
  return appeal_repo_->FindByUser(user_id);
}

}  // namespace secondhand
