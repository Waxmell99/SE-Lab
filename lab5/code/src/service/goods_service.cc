// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/service/goods_service.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "secondhand/domain/goods_state_machine.h"

namespace secondhand {

namespace {

constexpr int64_t kPublishRateWindowSeconds = 600;  // 10 minutes (REQ-022)
constexpr int kMaxPostsInWindow = 10;

std::string FormatPrice(double price) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.2f", price);
  return std::string(buf);
}

}  // namespace

GoodsService::GoodsService(Database* db,
                           GoodsRepository* goods_repo,
                           CategoryService* category_service,
                           PermissionService* permission_service,
                           LogService* log_service,
                           Clock* clock)
    : db_(db),
      goods_repo_(goods_repo),
      category_service_(category_service),
      permission_service_(permission_service),
      log_service_(log_service),
      clock_(clock) {}

ServiceResult<Goods> GoodsService::CreateGoods(
    const User& seller,
    int64_t category_id,
    const std::string& title,
    const std::string& description,
    double price,
    const std::string& condition,
    const std::string& location,
    const std::vector<std::string>& images,
    bool submit_immediately,
    const std::string& source_ip) {
  if (seller.role != UserRole::kBuyer || seller.status != AccountStatus::kActive) {
    return ServiceResult<Goods>::Failure(
        "管理员或非正常状态账号不能发布商品（REQ-001）");
  }
  if (title.empty() || description.empty()) {
    return ServiceResult<Goods>::Failure("商品标题和描述不能为空");
  }
  if (!std::isfinite(price) || price <= 0.0) {
    return ServiceResult<Goods>::Failure("商品价格必须为大于 0 的有效数值");
  }
  auto cat_check = category_service_->ValidateBindableLeafCategory(category_id);
  if (!cat_check.ok) {
    return ServiceResult<Goods>::Failure(cat_check.message);
  }

  // REQ-022: Rate limit sellers posting >10 goods within 10 minutes.
  const int64_t now = clock_->NowEpochSeconds();
  if (goods_repo_->CountPublishedRecentlyBySeller(
          seller.id, now - kPublishRateWindowSeconds) >= kMaxPostsInWindow) {
    return ServiceResult<Goods>::Failure("操作太频繁，请稍后再试");
  }

  Goods goods;
  goods.seller_id = seller.id;
  goods.category_id = category_id;
  goods.title = title;
  goods.description = description;
  goods.price = price;
  goods.condition = condition.empty() ? "九成新" : condition;
  goods.location = location.empty() ? "校区内" : location;
  goods.images = images;
  goods.status = GoodsStatus::kDraft;
  goods.version = 1;
  goods.created_at = now;

  if (submit_immediately) {
    auto next = GoodsStateMachine::Transition(goods.status,
                                              GoodsEvent::kSubmitReview);
    if (!next.ok || !next.data.has_value()) {
      return ServiceResult<Goods>::Failure(next.message);
    }
    goods.status = *next.data;
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Goods>::Failure("事务开启失败：" + err);
  }

  auto inserted = goods_repo_->Insert(goods);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ServiceResult<Goods>::Failure("创建商品失败：" + inserted.message);
  }
  goods.id = *inserted.data;

  log_service_->RecordOperation(
      seller.id, "卖家", "GOODS", goods.id,
      submit_immediately ? "发布商品并提交审核" : "创建商品草稿", "",
      ToDbString(goods.status), "标题：" + goods.title, "", source_ip);

  if (!tx.Commit(&err)) {
    return ServiceResult<Goods>::Failure("事务提交失败：" + err);
  }
  return ServiceResult<Goods>::Success(
      goods, submit_immediately ? "商品已提交审核" : "商品草稿已保存");
}

ServiceResult<Goods> GoodsService::SubmitForReview(
    const User& seller,
    int64_t goods_id,
    const std::string& source_ip) {
  auto existing = goods_repo_->FindById(goods_id);
  if (!existing.has_value()) {
    return ServiceResult<Goods>::Failure("商品不存在");
  }
  auto own = permission_service_->RequireOwnership(
      seller, existing->seller_id, "提交审核", "GOODS", goods_id,
      "这是别人的商品，你只能提交自己的商品审核", source_ip);
  if (!own.ok) {
    return ServiceResult<Goods>::Failure(own.message);
  }
  auto cat_check =
      category_service_->ValidateBindableLeafCategory(existing->category_id);
  if (!cat_check.ok) {
    return ServiceResult<Goods>::Failure(cat_check.message);
  }

  auto next = GoodsStateMachine::Transition(existing->status,
                                            GoodsEvent::kSubmitReview);
  if (!next.ok || !next.data.has_value()) {
    return ServiceResult<Goods>::Failure(next.message);
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Goods>::Failure("事务开启失败：" + err);
  }
  if (!goods_repo_->UpdateStatusAndOpinion(goods_id, *next.data, "")) {
    return ServiceResult<Goods>::Failure("提交审核失败");
  }
  log_service_->RecordOperation(seller.id, "卖家", "GOODS", goods_id,
                                "提交审核", ToDbString(existing->status),
                                ToDbString(*next.data), "卖家提交审核", "",
                                source_ip);
  if (!tx.Commit(&err)) {
    return ServiceResult<Goods>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<Goods>::Success(*goods_repo_->FindById(goods_id),
                                       "已提交管理员审核");
}

ServiceResult<Goods> GoodsService::ModifyGoods(
    const User& seller,
    int64_t goods_id,
    int64_t category_id,
    const std::string& title,
    const std::string& description,
    double new_price,
    const std::string& condition,
    const std::string& location,
    const std::vector<std::string>& images,
    const std::string& source_ip) {
  auto existing = goods_repo_->FindById(goods_id);
  if (!existing.has_value()) {
    return ServiceResult<Goods>::Failure("商品不存在");
  }
  auto own = permission_service_->RequireOwnership(
      seller, existing->seller_id, "修改商品", "GOODS", goods_id,
      "这是别人的商品，你只能修改自己的商品", source_ip);
  if (!own.ok) {
    return ServiceResult<Goods>::Failure(own.message);
  }
  if (existing->status == GoodsStatus::kReserved) {
    return ServiceResult<Goods>::Failure(
        "商品已预约期间禁止改价和修改描述，请先取消预约或拒绝预约（REQ-008/030）");
  }
  if (!existing->CanModify()) {
    return ServiceResult<Goods>::Failure(
        "当前状态（" + ToDisplayString(existing->status) + "）不允许修改商品");
  }
  if (title.empty() || description.empty() || !std::isfinite(new_price) ||
      new_price <= 0.0) {
    return ServiceResult<Goods>::Failure("标题、描述不能为空且价格须为大于 0 的有效数值");
  }
  auto cat_check = category_service_->ValidateBindableLeafCategory(category_id);
  if (!cat_check.ok) {
    return ServiceResult<Goods>::Failure(cat_check.message);
  }

  const double old_price = existing->price;
  Goods updated = *existing;
  updated.category_id = category_id;
  updated.title = title;
  updated.description = description;
  updated.price = new_price;
  updated.condition = condition;
  updated.location = location;
  if (!images.empty()) {
    updated.images = images;
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Goods>::Failure("事务开启失败：" + err);
  }
  if (!goods_repo_->UpdateContent(updated)) {
    return ServiceResult<Goods>::Failure("更新商品失败");
  }

  const bool price_changed = (old_price != new_price);
  const std::string action = price_changed ? "商品改价与编辑" : "编辑商品内容";
  const std::string before_s =
      "price=" + FormatPrice(old_price) + ",title=" + existing->title;
  const std::string after_s =
      "price=" + FormatPrice(new_price) + ",title=" + updated.title;
  log_service_->RecordOperation(seller.id, "卖家", "GOODS", goods_id, action,
                                before_s, after_s,
                                price_changed ? "卖家修改价格" : "卖家修改信息",
                                "", source_ip);

  if (!tx.Commit(&err)) {
    return ServiceResult<Goods>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<Goods>::Success(
      *goods_repo_->FindById(goods_id),
      price_changed ? "商品已更新，改价记录已写入日志" : "商品信息已更新");
}

ServiceResult<Goods> GoodsService::TakeDown(const User& actor,
                                            int64_t goods_id,
                                            const std::string& reason,
                                            const std::string& source_ip) {
  auto existing = goods_repo_->FindById(goods_id);
  if (!existing.has_value()) {
    return ServiceResult<Goods>::Failure("商品不存在");
  }
  const bool is_admin = (actor.role == UserRole::kAdmin);
  if (!is_admin) {
    auto own = permission_service_->RequireOwnership(
        actor, existing->seller_id, "下架商品", "GOODS", goods_id,
        "这是别人的商品，你只能下架自己的商品", source_ip);
    if (!own.ok) {
      return ServiceResult<Goods>::Failure(own.message);
    }
  }

  auto next = GoodsStateMachine::Transition(existing->status,
                                            GoodsEvent::kTakeDown);
  if (!next.ok || !next.data.has_value()) {
    return ServiceResult<Goods>::Failure(next.message);
  }

  ScopedTransaction tx(db_);
  std::string err;
  if (!tx.Begin(&err)) {
    return ServiceResult<Goods>::Failure("事务开启失败：" + err);
  }
  if (!goods_repo_->UpdateStatusAndOpinion(goods_id, *next.data, reason)) {
    return ServiceResult<Goods>::Failure("下架失败");
  }
  log_service_->RecordOperation(
      actor.id, is_admin ? "管理员" : "卖家", "GOODS", goods_id,
      is_admin ? "管理员下架商品" : "卖家下架商品", ToDbString(existing->status),
      ToDbString(*next.data), reason.empty() ? "主动下架" : reason, "",
      source_ip, is_admin);
  if (!tx.Commit(&err)) {
    return ServiceResult<Goods>::Failure("提交事务失败：" + err);
  }
  return ServiceResult<Goods>::Success(*goods_repo_->FindById(goods_id),
                                       "商品已下架，再次上架需重新提交审核");
}

ServiceResult<Goods> GoodsService::CopyAsNew(const User& seller,
                                             int64_t goods_id,
                                             const std::string& source_ip) {
  auto existing = goods_repo_->FindById(goods_id);
  if (!existing.has_value()) {
    return ServiceResult<Goods>::Failure("商品不存在");
  }
  auto own = permission_service_->RequireOwnership(
      seller, existing->seller_id, "复制再卖", "GOODS", goods_id,
      "只能复制自己发布的商品", source_ip);
  if (!own.ok) {
    return ServiceResult<Goods>::Failure(own.message);
  }

  Goods copy = existing->CopyAsNew(clock_->NowEpochSeconds());
  auto inserted = goods_repo_->Insert(copy);
  if (!inserted.ok || !inserted.data.has_value()) {
    return ServiceResult<Goods>::Failure("复制商品失败：" + inserted.message);
  }
  copy.id = *inserted.data;
  log_service_->RecordOperation(seller.id, "卖家", "GOODS", copy.id, "复制再卖",
                                "source_goods=" + std::to_string(goods_id),
                                "DRAFT", "基于历史商品复制为新草稿", "",
                                source_ip);
  return ServiceResult<Goods>::Success(copy, "已复制为新商品草稿，请重新提交审核");
}

std::optional<Goods> GoodsService::FindById(int64_t goods_id) const {
  return goods_repo_->FindById(goods_id);
}

std::vector<Goods> GoodsService::ListBySeller(int64_t seller_id) const {
  return goods_repo_->FindBySeller(seller_id);
}

std::vector<Goods> GoodsService::ListByStatus(GoodsStatus status) const {
  return goods_repo_->FindByStatus(status);
}

// ==================== SearchService ====================

SearchService::SearchService(GoodsRepository* goods_repo)
    : goods_repo_(goods_repo) {}

SearchPage SearchService::Search(const GoodsQuery& query) const {
  return goods_repo_->Search(query);
}

}  // namespace secondhand
