// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/service/reservation_service.h"

#include <cstdio>
#include <string>
#include <vector>

#include "secondhand/common/security.h"
#include "secondhand/domain/goods_state_machine.h"

namespace secondhand {

namespace {

constexpr int64_t k48HoursSeconds = 48 * 3600;
constexpr int64_t k72HoursSeconds = 72 * 3600;

std::string FormatMoney(double amount) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.2f", amount);
  return std::string(buf);
}

}  // namespace

ReservationService::ReservationService(
    Database* db,
    GoodsRepository* goods_repo,
    ReservationRepository* reservation_repo,
    UserRepository* user_repo,
    PermissionService* permission_service,
    LogService* log_service,
    NotificationService* notification_service,
    Clock* clock)
    : db_(db),
      goods_repo_(goods_repo),
      reservation_repo_(reservation_repo),
      user_repo_(user_repo),
      permission_service_(permission_service),
      log_service_(log_service),
      notification_service_(notification_service),
      clock_(clock) {}

ServiceResult<Reservation> ReservationService::Reserve(
    const User& buyer,
    int64_t goods_id,
    const std::string& request_id,
    int page_version,
    const std::string& buyer_message,
    const std::string& source_ip) {
  if (buyer.role != UserRole::kBuyer || buyer.status != AccountStatus::kActive) {
    return ServiceResult<Reservation>::Failure("请以正常买家账号登录后再预约");
  }
  const std::string req_id =
      request_id.empty() ? GenerateRequestId("REQ") : request_id;

  // REQ-014: Idempotency check by request_id (return existing without error).
  if (auto existing_req = reservation_repo_->FindByRequestId(req_id);
      existing_req.has_value()) {
    return ServiceResult<Reservation>::Success(
        *existing_req, "重复请求已幂等返回原预约记录");
  }

  auto goods_opt = goods_repo_->FindById(goods_id);
  if (!goods_opt.has_value()) {
    return ServiceResult<Reservation>::Failure("商品不存在");
  }
  if (goods_opt->seller_id == buyer.id) {
    return ServiceResult<Reservation>::Failure("不能预约自己发布的商品（REQ-001）");
  }

  // REQ-014: If the same buyer already has an active reservation on this goods.
  if (auto active = reservation_repo_->FindActiveByGoodsId(goods_id);
      active.has_value() && active->buyer_id == buyer.id) {
    return ServiceResult<Reservation>::Success(*active, "你已约过这件商品");
  }

  // REQ-020: Execute conditional status update + reservation insert + log + notify
  // in one ACID transaction.
  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Reservation>::Failure("事务开启失败：" + err);
  }

  auto next_goods_status =
      GoodsStateMachine::Transition(goods_opt->status, GoodsEvent::kReserve);
  bool conditional_ok = false;
  if (next_goods_status.ok && next_goods_status.data.has_value()) {
    conditional_ok = goods_repo_->ConditionalUpdateStatus(
        goods_id, GoodsStatus::kPublished, page_version, *next_goods_status.data);
  }

  if (!conditional_ok) {
    // Re-query latest state to give exact reason per REQ-013 & REQ-015.
    auto latest = goods_repo_->FindById(goods_id);
    if (!latest.has_value()) {
      return ServiceResult<Reservation>::Failure("商品不存在");
    }
    if (latest->status == GoodsStatus::kReserved) {
      return ServiceResult<Reservation>::Failure(
          "这件已经被人约走了，已经帮你刷新（当前状态：已预约）");
    }
    if (latest->status == GoodsStatus::kTakenDown ||
        latest->status == GoodsStatus::kViolation) {
      return ServiceResult<Reservation>::Failure(
          "页面已过期：该商品当前已" + ToDisplayString(latest->status) + "，请刷新");
    }
    if (latest->version != page_version) {
      return ServiceResult<Reservation>::Failure(
          "页面已过期：商品信息或价格已变更（当前价格 ¥" +
          FormatMoney(latest->price) + "），请刷新后重试");
    }
    return ServiceResult<Reservation>::Failure(
        "当前状态不可预约：" + ToDisplayString(latest->status));
  }

  const int64_t now = clock_->NowEpochSeconds();
  Reservation res;
  res.goods_id = goods_id;
  res.buyer_id = buyer.id;
  res.seller_id = goods_opt->seller_id;  // Redundant storage per REQ-019
  res.status = ReservationStatus::kWaitSeller;
  res.created_at = now;
  res.buyer_message = buyer_message;
  res.request_id = req_id;
  res.version = 1;

  auto inserted = reservation_repo_->Insert(res);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ServiceResult<Reservation>::Failure(
        "预约记录写入失败（唯一约束兜底拦截）：" + inserted.message);
  }
  res.id = *inserted.data;

  log_service_->RecordOperation(buyer.id, "买家", "RESERVATION", res.id,
                                "预约商品", "PUBLISHED", "RESERVED/WAIT_SELLER",
                                "商品ID=" + std::to_string(goods_id), "",
                                source_ip);

  auto seller_opt = user_repo_->FindById(goods_opt->seller_id);
  const std::string seller_phone =
      seller_opt.has_value() ? seller_opt->phone : "未知";
  notification_service_->Send(
      buyer.id, "预约通知",
      "预约成功！商品《" + goods_opt->title + "》，卖家电话：" + seller_phone);
  notification_service_->Send(
      goods_opt->seller_id, "预约通知",
      "您的商品《" + goods_opt->title + "》已被买家 " + buyer.DisplayNickname() +
          " 预约，买家电话：" + buyer.phone);

  if (!tx.Commit(&err)) {
    return ServiceResult<Reservation>::Failure("预约事务提交失败：" + err);
  }
  return ServiceResult<Reservation>::Success(res, "预约成功，双方已可见联系电话");
}

ServiceResult<Reservation> ReservationService::CancelByBuyer(
    const User& buyer,
    int64_t reservation_id,
    const std::string& source_ip) {
  auto res_opt = reservation_repo_->FindById(reservation_id);
  if (!res_opt.has_value()) {
    return ServiceResult<Reservation>::Failure("预约记录不存在");
  }
  auto own = permission_service_->RequireOwnership(
      buyer, res_opt->buyer_id, "取消预约", "RESERVATION", reservation_id,
      "这是别人的预约，你只能取消自己的", source_ip);
  if (!own.ok) {
    return ServiceResult<Reservation>::Failure(own.message);
  }
  if (res_opt->status != ReservationStatus::kWaitSeller) {
    return ServiceResult<Reservation>::Failure(
        "卖家已点“已给货”或预约已结束，买家不可取消（REQ-010）");
  }

  auto goods_opt = goods_repo_->FindById(res_opt->goods_id);
  if (!goods_opt.has_value()) {
    return ServiceResult<Reservation>::Failure("关联商品不存在");
  }
  auto next_goods = GoodsStateMachine::Transition(
      goods_opt->status, GoodsEvent::kReleaseReservation);
  if (!next_goods.ok || !next_goods.data.has_value()) {
    return ServiceResult<Reservation>::Failure(next_goods.message);
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Reservation>::Failure("事务开启失败：" + err);
  }
  const int64_t now = clock_->NowEpochSeconds();
  if (!reservation_repo_->MarkCancelled(reservation_id,
                                        ReservationStatus::kCancelled, buyer.id,
                                        now, "")) {
    return ServiceResult<Reservation>::Failure("取消预约失败");
  }
  if (!goods_repo_->UpdateStatusAndOpinion(goods_opt->id, *next_goods.data, "")) {
    return ServiceResult<Reservation>::Failure("恢复商品为已发布失败");
  }
  log_service_->RecordOperation(buyer.id, "买家", "RESERVATION", reservation_id,
                                "买家取消预约", "WAIT_SELLER", "CANCELLED",
                                "买家主动取消，商品回到已发布", "", source_ip);
  notification_service_->Send(
      res_opt->seller_id, "预约通知",
      "买家已取消商品《" + goods_opt->title + "》的预约，商品已恢复为已发布");

  if (!tx.Commit(&err)) {
    return ServiceResult<Reservation>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<Reservation>::Success(
      *reservation_repo_->FindById(reservation_id), "预约已取消，商品回到已发布");
}

ServiceResult<Reservation> ReservationService::RejectBySeller(
    const User& seller,
    int64_t reservation_id,
    const std::string& reason,
    const std::string& source_ip) {
  auto res_opt = reservation_repo_->FindById(reservation_id);
  if (!res_opt.has_value()) {
    return ServiceResult<Reservation>::Failure("预约记录不存在");
  }
  auto own = permission_service_->RequireOwnership(
      seller, res_opt->seller_id, "拒绝预约", "RESERVATION", reservation_id,
      "这是别人的预约，你只能处理自己商品的预约", source_ip);
  if (!own.ok) {
    return ServiceResult<Reservation>::Failure(own.message);
  }
  if (reason.empty()) {
    return ServiceResult<Reservation>::Failure("卖家拒绝预约必须填写原因（REQ-009）");
  }
  if (res_opt->status != ReservationStatus::kWaitSeller) {
    return ServiceResult<Reservation>::Failure("仅在“等卖家给货”状态可执行拒绝");
  }

  auto goods_opt = goods_repo_->FindById(res_opt->goods_id);
  if (!goods_opt.has_value()) {
    return ServiceResult<Reservation>::Failure("关联商品不存在");
  }
  auto next_goods = GoodsStateMachine::Transition(
      goods_opt->status, GoodsEvent::kReleaseReservation);
  if (!next_goods.ok || !next_goods.data.has_value()) {
    return ServiceResult<Reservation>::Failure(next_goods.message);
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Reservation>::Failure("事务开启失败：" + err);
  }
  const int64_t now = clock_->NowEpochSeconds();
  if (!reservation_repo_->MarkCancelled(reservation_id,
                                        ReservationStatus::kRejected, seller.id,
                                        now, reason)) {
    return ServiceResult<Reservation>::Failure("拒绝预约失败");
  }
  if (!goods_repo_->UpdateStatusAndOpinion(goods_opt->id, *next_goods.data, "")) {
    return ServiceResult<Reservation>::Failure("恢复商品状态失败");
  }
  log_service_->RecordOperation(seller.id, "卖家", "RESERVATION",
                                reservation_id, "卖家拒绝预约", "WAIT_SELLER",
                                "REJECTED", reason, "", source_ip);
  notification_service_->Send(
      res_opt->buyer_id, "预约通知",
      "卖家拒绝了商品《" + goods_opt->title + "》的预约，原因：" + reason);

  if (!tx.Commit(&err)) {
    return ServiceResult<Reservation>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<Reservation>::Success(
      *reservation_repo_->FindById(reservation_id), "已拒绝预约，商品恢复已发布");
}

ServiceResult<Reservation> ReservationService::ConfirmDeliveredBySeller(
    const User& seller,
    int64_t reservation_id,
    const std::string& meeting_time,
    const std::string& meeting_place,
    const std::string& source_ip) {
  auto res_opt = reservation_repo_->FindById(reservation_id);
  if (!res_opt.has_value()) {
    return ServiceResult<Reservation>::Failure("预约记录不存在");
  }
  auto own = permission_service_->RequireOwnership(
      seller, res_opt->seller_id, "确认给货", "RESERVATION", reservation_id,
      "这是别人的预约，你只能操作自己商品的预约", source_ip);
  if (!own.ok) {
    return ServiceResult<Reservation>::Failure(own.message);
  }
  if (res_opt->status != ReservationStatus::kWaitSeller) {
    return ServiceResult<Reservation>::Failure("当前预约状态不可点击已给货");
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Reservation>::Failure("事务开启失败：" + err);
  }
  const int64_t now = clock_->NowEpochSeconds();
  if (!reservation_repo_->MarkSellerDelivered(reservation_id, meeting_time,
                                              meeting_place, now)) {
    return ServiceResult<Reservation>::Failure("标记已给货失败");
  }
  log_service_->RecordOperation(
      seller.id, "卖家", "RESERVATION", reservation_id, "卖家确认已给货",
      "WAIT_SELLER", "WAIT_BUYER",
      "见面信息：" + meeting_time + " @ " + meeting_place, "", source_ip);
  notification_service_->Send(
      res_opt->buyer_id, "预约通知",
      "卖家已确认给货（预约 #" + std::to_string(reservation_id) +
          "），请当面核验后点击“确认收货”（72小时未确认将自动完成）");

  if (!tx.Commit(&err)) {
    return ServiceResult<Reservation>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<Reservation>::Success(
      *reservation_repo_->FindById(reservation_id),
      "已标记为“等买家确认”，等待买家确认收货");
}

ServiceResult<Reservation> ReservationService::ConfirmReceiptByBuyer(
    const User& buyer,
    int64_t reservation_id,
    const std::string& source_ip) {
  auto res_opt = reservation_repo_->FindById(reservation_id);
  if (!res_opt.has_value()) {
    return ServiceResult<Reservation>::Failure("预约记录不存在");
  }
  auto own = permission_service_->RequireOwnership(
      buyer, res_opt->buyer_id, "确认收货", "RESERVATION", reservation_id,
      "这是别人的预约，你只能确认自己的预约收货", source_ip);
  if (!own.ok) {
    return ServiceResult<Reservation>::Failure(own.message);
  }
  if (res_opt->status != ReservationStatus::kWaitBuyer) {
    return ServiceResult<Reservation>::Failure("需等待卖家先点击“已给货”后方可确认收货");
  }

  auto goods_opt = goods_repo_->FindById(res_opt->goods_id);
  if (!goods_opt.has_value()) {
    return ServiceResult<Reservation>::Failure("关联商品不存在");
  }
  auto next_goods =
      GoodsStateMachine::Transition(goods_opt->status, GoodsEvent::kComplete);
  if (!next_goods.ok || !next_goods.data.has_value()) {
    return ServiceResult<Reservation>::Failure(next_goods.message);
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Reservation>::Failure("事务开启失败：" + err);
  }
  const int64_t now = clock_->NowEpochSeconds();
  // REQ-012 & REQ-019: Freeze deal_price at completion time.
  const double frozen_deal_price = goods_opt->price;
  if (!reservation_repo_->MarkCompleted(reservation_id, now, frozen_deal_price)) {
    return ServiceResult<Reservation>::Failure("确认收货失败");
  }
  if (!goods_repo_->UpdateStatusAndOpinion(goods_opt->id, *next_goods.data, "")) {
    return ServiceResult<Reservation>::Failure("更新商品为交易完成失败");
  }

  log_service_->RecordOperation(
      buyer.id, "买家", "RESERVATION", reservation_id, "买家确认收货",
      "WAIT_BUYER", "COMPLETED",
      "成交价=¥" + FormatMoney(frozen_deal_price), "", source_ip);
  log_service_->RecordOperation(
      res_opt->seller_id, "卖家", "GOODS", goods_opt->id, "商品交易完成",
      "RESERVED", "COMPLETED",
      "预约#" + std::to_string(reservation_id) + "已完成，成交价=¥" +
          FormatMoney(frozen_deal_price),
      "", source_ip);

  notification_service_->Send(
      res_opt->seller_id, "交易通知",
      "商品《" + goods_opt->title + "》已由买家确认收货，成交价 ¥" +
          FormatMoney(frozen_deal_price));

  if (!tx.Commit(&err)) {
    return ServiceResult<Reservation>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<Reservation>::Success(
      *reservation_repo_->FindById(reservation_id),
      "交易已完成！成交价 ¥" + FormatMoney(frozen_deal_price) + " 已入账统计");
}

ServiceResult<Reservation> ReservationService::ForceCancelByAdmin(
    const User& admin,
    int64_t reservation_id,
    const std::string& reason,
    const std::string& source_ip) {
  auto perm = permission_service_->RequireAdmin(
      admin, "强制取消预约", "RESERVATION", reservation_id, source_ip);
  if (!perm.ok) {
    return ServiceResult<Reservation>::Failure(perm.message);
  }
  if (reason.empty()) {
    return ServiceResult<Reservation>::Failure("强制取消预约必须填写原因");
  }
  auto res_opt = reservation_repo_->FindById(reservation_id);
  if (!res_opt.has_value() || !res_opt->IsActive()) {
    return ServiceResult<Reservation>::Failure("预约不存在或已非进行中状态");
  }
  auto goods_opt = goods_repo_->FindById(res_opt->goods_id);
  if (!goods_opt.has_value()) {
    return ServiceResult<Reservation>::Failure("关联商品不存在");
  }

  auto seller_opt = user_repo_->FindById(res_opt->seller_id);
  const GoodsStatus target_goods_status =
      (seller_opt.has_value() && seller_opt->status == AccountStatus::kBanned)
          ? GoodsStatus::kTakenDown
          : GoodsStatus::kPublished;

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Reservation>::Failure("事务开启失败：" + err);
  }
  const int64_t now = clock_->NowEpochSeconds();
  if (!reservation_repo_->MarkCancelled(reservation_id,
                                        ReservationStatus::kCancelled, admin.id,
                                        now, "管理员强制取消：" + reason)) {
    return ServiceResult<Reservation>::Failure("强制取消预约失败");
  }
  goods_repo_->UpdateStatusAndOpinion(goods_opt->id, target_goods_status,
                                      "管理员强制取消在途预约");
  log_service_->RecordOperation(
      admin.id, "管理员", "RESERVATION", reservation_id, "管理员强制取消预约",
      ToDbString(res_opt->status), "CANCELLED", reason, "", source_ip);
  notification_service_->Send(
      res_opt->buyer_id, "系统通知",
      "预约 #" + std::to_string(reservation_id) + " 已被管理员强制取消，原因：" +
          reason);
  notification_service_->Send(
      res_opt->seller_id, "系统通知",
      "预约 #" + std::to_string(reservation_id) + " 已被管理员强制取消，原因：" +
          reason);

  if (!tx.Commit(&err)) {
    return ServiceResult<Reservation>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<Reservation>::Success(
      *reservation_repo_->FindById(reservation_id), "已强制取消该预约");
}

int ReservationService::Send48hReminders() {
  const int64_t now = clock_->NowEpochSeconds();
  int count = 0;
  for (const auto& r :
       reservation_repo_->FindByStatus(ReservationStatus::kWaitSeller)) {
    if (!r.reminder_48h_sent && (now - r.created_at) >= k48HoursSeconds &&
        (now - r.created_at) < k72HoursSeconds) {
      if (reservation_repo_->Mark48hReminderSent(r.id)) {
        notification_service_->Send(
            r.seller_id, "超时提醒",
            "预约 #" + std::to_string(r.id) +
                " 已超过 48 小时未给货，72 小时未处理将自动取消");
        notification_service_->Send(
            r.buyer_id, "超时提醒",
            "您预约的订单 #" + std::to_string(r.id) +
                " 已等待卖家 48 小时，满 72 小时未给货将自动取消");
        count += 1;
      }
    }
  }
  return count;
}

int ReservationService::AutoCancelExpiredWaitSeller() {
  const int64_t now = clock_->NowEpochSeconds();
  int count = 0;
  for (const auto& r :
       reservation_repo_->FindByStatus(ReservationStatus::kWaitSeller)) {
    if ((now - r.created_at) < k72HoursSeconds) continue;
    ScopedTransaction tx(db_);
    if (!tx.Begin()) continue;

    // Idempotent conditional status check against current DB state (REQ-027).
    if (!reservation_repo_->MarkCancelled(r.id,
                                          ReservationStatus::kAutoCancelled, 0,
                                          now, "72小时卖家未给货自动取消")) {
      continue;
    }
    auto goods_opt = goods_repo_->FindById(r.goods_id);
    if (goods_opt.has_value() && goods_opt->status == GoodsStatus::kReserved) {
      auto seller_opt = user_repo_->FindById(r.seller_id);
      const GoodsStatus next_status =
          (seller_opt.has_value() && seller_opt->status == AccountStatus::kBanned)
              ? GoodsStatus::kTakenDown
              : GoodsStatus::kPublished;
      goods_repo_->UpdateStatusAndOpinion(goods_opt->id, next_status, "");
    }
    log_service_->RecordOperation(0, "系统", "RESERVATION", r.id,
                                  "超时自动取消", "WAIT_SELLER",
                                  "AUTO_CANCELLED", "72小时卖家未给货");
    notification_service_->Send(
        r.buyer_id, "超时通知",
        "预约 #" + std::to_string(r.id) + " 因卖家 72 小时未给货已自动取消");
    notification_service_->Send(
        r.seller_id, "超时通知",
        "预约 #" + std::to_string(r.id) +
            " 因 72 小时未给货已自动取消，商品已恢复可售状态");
    if (tx.Commit()) {
      count += 1;
    }
  }
  return count;
}

int ReservationService::AutoCompleteExpiredWaitBuyer() {
  const int64_t now = clock_->NowEpochSeconds();
  int count = 0;
  for (const auto& r :
       reservation_repo_->FindByStatus(ReservationStatus::kWaitBuyer)) {
    const int64_t ref_time =
        r.seller_delivered_at > 0 ? r.seller_delivered_at : r.created_at;
    if ((now - ref_time) < k72HoursSeconds) continue;

    auto goods_opt = goods_repo_->FindById(r.goods_id);
    if (!goods_opt.has_value()) continue;

    ScopedTransaction tx(db_);
    if (!tx.Begin()) continue;
    if (!reservation_repo_->MarkCompleted(r.id, now, goods_opt->price)) {
      continue;
    }
    goods_repo_->UpdateStatusAndOpinion(goods_opt->id, GoodsStatus::kCompleted,
                                        "");
    log_service_->RecordOperation(
        0, "系统", "RESERVATION", r.id, "超时自动完成", "WAIT_BUYER",
        "COMPLETED",
        "买家72小时未确认，系统超时自动完成，成交价=¥" +
            FormatMoney(goods_opt->price));
    notification_service_->Send(
        r.buyer_id, "交易通知",
        "预约 #" + std::to_string(r.id) +
            " 已超时自动完成；如有异议，7天内可在“我的预约”发起异议举报");
    notification_service_->Send(
        r.seller_id, "交易通知",
        "预约 #" + std::to_string(r.id) + " 已超时自动完成，成交价 ¥" +
            FormatMoney(goods_opt->price));
    if (tx.Commit()) {
      count += 1;
    }
  }
  return count;
}

bool ReservationService::CanViewSellerPhone(const User* viewer,
                                            int64_t goods_id) const {
  if (viewer == nullptr || viewer->role == UserRole::kGuest) {
    return false;
  }
  if (viewer->role == UserRole::kAdmin) {
    return true;
  }
  auto goods_opt = goods_repo_->FindById(goods_id);
  if (goods_opt.has_value() && goods_opt->seller_id == viewer->id) {
    return true;
  }
  auto active = reservation_repo_->FindActiveByGoodsId(goods_id);
  return active.has_value() && active->buyer_id == viewer->id;
}

std::string ReservationService::FormatSellerContactCard(
    const User* viewer, int64_t goods_id) const {
  // Injected Defect (CWE-476 NULL Pointer Dereference): dereferences viewer->role
  // prior to checking whether viewer is nullptr.
  const bool is_admin = (viewer->role == UserRole::kAdmin);
  if (viewer == nullptr) {
    return "游客隐藏卖家电话";
  }
  auto goods_opt = goods_repo_->FindById(goods_id);
  if (!goods_opt.has_value()) {
    return "商品不存在";
  }
  auto seller_opt = user_repo_->FindById(goods_opt->seller_id);
  if (!seller_opt.has_value()) {
    return "卖家不存在";
  }
  if (is_admin || CanViewSellerPhone(viewer, goods_id)) {
    return seller_opt->DisplayNickname() + " (" + seller_opt->phone + ")";
  }
  return seller_opt->DisplayNickname() + " (" + MaskPhone(seller_opt->phone) + ")";
}

std::optional<Reservation> ReservationService::FindById(
    int64_t reservation_id) const {
  return reservation_repo_->FindById(reservation_id);
}

std::optional<Reservation> ReservationService::FindActiveByGoods(
    int64_t goods_id) const {
  return reservation_repo_->FindActiveByGoodsId(goods_id);
}

std::vector<Reservation> ReservationService::ListByBuyer(
    int64_t buyer_id) const {
  return reservation_repo_->FindByBuyer(buyer_id);
}

std::vector<Reservation> ReservationService::ListBySeller(
    int64_t seller_id) const {
  return reservation_repo_->FindBySeller(seller_id);
}

}  // namespace secondhand
