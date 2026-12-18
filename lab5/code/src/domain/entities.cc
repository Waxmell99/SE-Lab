// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/domain/entities.h"

#include <string>

namespace secondhand {

bool User::IsSeller() const {
  return role == UserRole::kBuyer && published_goods_count > 0;
}

bool User::IsLocked(int64_t now_epoch) const {
  return lock_until > now_epoch;
}

bool User::IsReportBanned(int64_t now_epoch) const {
  return report_ban_until > now_epoch;
}

std::string User::DisplayNickname() const {
  if (status == AccountStatus::kDeregistered) {
    return "已注销用户";
  }
  return nickname;
}

bool Category::CanDelete() const {
  return goods_count == 0;
}

bool Goods::CanModify() const {
  return status == GoodsStatus::kDraft ||
         status == GoodsStatus::kPublished ||
         status == GoodsStatus::kTakenDown;
}

Goods Goods::CopyAsNew(int64_t now_epoch) const {
  Goods copy;
  copy.seller_id = seller_id;
  copy.category_id = category_id;
  copy.title = title;
  copy.description = description;
  copy.price = price;
  copy.condition = condition;
  copy.location = location;
  copy.images = images;
  copy.status = GoodsStatus::kDraft;
  copy.review_opinion.clear();
  copy.version = 1;
  copy.created_at = now_epoch;
  copy.published_at = 0;
  return copy;
}

bool Reservation::IsActive() const {
  return status == ReservationStatus::kWaitSeller ||
         status == ReservationStatus::kWaitBuyer;
}

}  // namespace secondhand
