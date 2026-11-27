// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/domain/enums.h"

#include <string>

namespace secondhand {

std::string ToDbString(UserRole role) {
  switch (role) {
    case UserRole::kGuest:
      return "GUEST";
    case UserRole::kBuyer:
      return "BUYER";
    case UserRole::kAdmin:
      return "ADMIN";
  }
  return "BUYER";
}

std::string ToDisplayString(UserRole role) {
  switch (role) {
    case UserRole::kGuest:
      return "游客";
    case UserRole::kBuyer:
      return "买家/卖家";
    case UserRole::kAdmin:
      return "管理员";
  }
  return "未知";
}

UserRole ParseUserRole(const std::string& text) {
  if (text == "ADMIN") return UserRole::kAdmin;
  if (text == "GUEST") return UserRole::kGuest;
  return UserRole::kBuyer;
}

std::string ToDbString(AccountStatus status) {
  switch (status) {
    case AccountStatus::kActive:
      return "ACTIVE";
    case AccountStatus::kBanned:
      return "BANNED";
    case AccountStatus::kDeregistered:
      return "DEREGISTERED";
  }
  return "ACTIVE";
}

std::string ToDisplayString(AccountStatus status) {
  switch (status) {
    case AccountStatus::kActive:
      return "正常";
    case AccountStatus::kBanned:
      return "已封禁";
    case AccountStatus::kDeregistered:
      return "已注销";
  }
  return "未知";
}

AccountStatus ParseAccountStatus(const std::string& text) {
  if (text == "BANNED") return AccountStatus::kBanned;
  if (text == "DEREGISTERED") return AccountStatus::kDeregistered;
  return AccountStatus::kActive;
}

std::string ToDbString(GoodsStatus status) {
  switch (status) {
    case GoodsStatus::kDraft:
      return "DRAFT";
    case GoodsStatus::kPendingReview:
      return "PENDING_REVIEW";
    case GoodsStatus::kPublished:
      return "PUBLISHED";
    case GoodsStatus::kReserved:
      return "RESERVED";
    case GoodsStatus::kCompleted:
      return "COMPLETED";
    case GoodsStatus::kTakenDown:
      return "TAKEN_DOWN";
    case GoodsStatus::kViolation:
      return "VIOLATION";
  }
  return "DRAFT";
}

std::string ToDisplayString(GoodsStatus status) {
  switch (status) {
    case GoodsStatus::kDraft:
      return "草稿";
    case GoodsStatus::kPendingReview:
      return "待审核";
    case GoodsStatus::kPublished:
      return "已发布";
    case GoodsStatus::kReserved:
      return "已预约";
    case GoodsStatus::kCompleted:
      return "交易完成";
    case GoodsStatus::kTakenDown:
      return "已下架";
    case GoodsStatus::kViolation:
      return "违规";
  }
  return "未知";
}

GoodsStatus ParseGoodsStatus(const std::string& text) {
  if (text == "PENDING_REVIEW") return GoodsStatus::kPendingReview;
  if (text == "PUBLISHED") return GoodsStatus::kPublished;
  if (text == "RESERVED") return GoodsStatus::kReserved;
  if (text == "COMPLETED") return GoodsStatus::kCompleted;
  if (text == "TAKEN_DOWN") return GoodsStatus::kTakenDown;
  if (text == "VIOLATION") return GoodsStatus::kViolation;
  return GoodsStatus::kDraft;
}

std::string ToDbString(ReservationStatus status) {
  switch (status) {
    case ReservationStatus::kWaitSeller:
      return "WAIT_SELLER";
    case ReservationStatus::kWaitBuyer:
      return "WAIT_BUYER";
    case ReservationStatus::kCompleted:
      return "COMPLETED";
    case ReservationStatus::kCancelled:
      return "CANCELLED";
    case ReservationStatus::kRejected:
      return "REJECTED";
    case ReservationStatus::kTerminatedViolation:
      return "TERMINATED_VIOLATION";
    case ReservationStatus::kAutoCancelled:
      return "AUTO_CANCELLED";
  }
  return "WAIT_SELLER";
}

std::string ToDisplayString(ReservationStatus status) {
  switch (status) {
    case ReservationStatus::kWaitSeller:
      return "等卖家给货";
    case ReservationStatus::kWaitBuyer:
      return "等买家确认";
    case ReservationStatus::kCompleted:
      return "已完成";
    case ReservationStatus::kCancelled:
      return "已取消";
    case ReservationStatus::kRejected:
      return "卖家已拒绝";
    case ReservationStatus::kTerminatedViolation:
      return "因商品违规终止";
    case ReservationStatus::kAutoCancelled:
      return "超时自动取消";
  }
  return "未知";
}

ReservationStatus ParseReservationStatus(const std::string& text) {
  if (text == "WAIT_BUYER") return ReservationStatus::kWaitBuyer;
  if (text == "COMPLETED") return ReservationStatus::kCompleted;
  if (text == "CANCELLED") return ReservationStatus::kCancelled;
  if (text == "REJECTED") return ReservationStatus::kRejected;
  if (text == "TERMINATED_VIOLATION") {
    return ReservationStatus::kTerminatedViolation;
  }
  if (text == "AUTO_CANCELLED") return ReservationStatus::kAutoCancelled;
  return ReservationStatus::kWaitSeller;
}

std::string ToDbString(ReportStatus status) {
  switch (status) {
    case ReportStatus::kPending:
      return "PENDING";
    case ReportStatus::kClosed:
      return "CLOSED";
    case ReportStatus::kWarned:
      return "WARNED";
    case ReportStatus::kViolated:
      return "VIOLATED";
  }
  return "PENDING";
}

std::string ToDisplayString(ReportStatus status) {
  switch (status) {
    case ReportStatus::kPending:
      return "待处理";
    case ReportStatus::kClosed:
      return "不受理";
    case ReportStatus::kWarned:
      return "已警告卖家";
    case ReportStatus::kViolated:
      return "已判违规";
  }
  return "未知";
}

ReportStatus ParseReportStatus(const std::string& text) {
  if (text == "CLOSED") return ReportStatus::kClosed;
  if (text == "WARNED") return ReportStatus::kWarned;
  if (text == "VIOLATED") return ReportStatus::kViolated;
  return ReportStatus::kPending;
}

std::string ToDbString(PenaltyType type) {
  switch (type) {
    case PenaltyType::kWarning:
      return "WARNING";
    case PenaltyType::kBan:
      return "BAN";
  }
  return "WARNING";
}

std::string ToDisplayString(PenaltyType type) {
  switch (type) {
    case PenaltyType::kWarning:
      return "警告";
    case PenaltyType::kBan:
      return "封号";
  }
  return "未知";
}

PenaltyType ParsePenaltyType(const std::string& text) {
  if (text == "BAN") return PenaltyType::kBan;
  return PenaltyType::kWarning;
}

}  // namespace secondhand
