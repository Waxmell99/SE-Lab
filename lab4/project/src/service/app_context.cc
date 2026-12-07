// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/service/app_context.h"

#include <memory>
#include <string>
#include <utility>

#include "secondhand/common/security.h"

namespace secondhand {

AppContext::AppContext(const std::string& db_path,
                       const std::string& backup_dir,
                       std::unique_ptr<Clock> clock)
    : db_path_(db_path),
      backup_dir_(backup_dir),
      clock_(clock ? std::move(clock) : std::make_unique<SystemClock>()) {}

bool AppContext::Initialize(std::string* error_out) {
  if (!db_.Open(db_path_, error_out)) {
    return false;
  }
  if (!db_.InitializeSchema(error_out)) {
    return false;
  }

  user_repo_ = std::make_unique<UserRepository>(&db_);
  category_repo_ = std::make_unique<CategoryRepository>(&db_);
  goods_repo_ = std::make_unique<GoodsRepository>(&db_);
  reservation_repo_ = std::make_unique<ReservationRepository>(&db_);
  report_repo_ = std::make_unique<ReportRepository>(&db_);
  penalty_repo_ = std::make_unique<PenaltyRepository>(&db_);
  appeal_repo_ = std::make_unique<AppealRepository>(&db_);
  log_repo_ = std::make_unique<LogRepository>(&db_);
  notification_repo_ = std::make_unique<NotificationRepository>(&db_);

  log_service_ = std::make_unique<LogService>(
      log_repo_.get(), user_repo_.get(), goods_repo_.get(),
      reservation_repo_.get(), clock_.get());
  notification_service_ = std::make_unique<NotificationService>(
      notification_repo_.get(), user_repo_.get(), clock_.get());
  statistics_service_ = std::make_unique<StatisticsService>(
      goods_repo_.get(), reservation_repo_.get(), report_repo_.get(),
      user_repo_.get());
  scheduler_service_ = std::make_unique<SchedulerService>(
      notification_service_.get(), log_service_.get(), clock_.get());
  backup_service_ = std::make_unique<BackupService>(
      &db_, log_service_.get(), clock_.get(), backup_dir_);

  permission_service_ = std::make_unique<PermissionService>(
      log_service_.get(), notification_service_.get());
  auth_service_ = std::make_unique<AuthService>(
      user_repo_.get(), log_service_.get(), clock_.get());
  user_service_ = std::make_unique<UserService>(
      &db_, user_repo_.get(), goods_repo_.get(), log_service_.get());

  category_service_ = std::make_unique<CategoryService>(
      category_repo_.get(), permission_service_.get(), log_service_.get());
  goods_service_ = std::make_unique<GoodsService>(
      &db_, goods_repo_.get(), category_service_.get(),
      permission_service_.get(), log_service_.get(), clock_.get());
  search_service_ = std::make_unique<SearchService>(goods_repo_.get());
  reservation_service_ = std::make_unique<ReservationService>(
      &db_, goods_repo_.get(), reservation_repo_.get(), user_repo_.get(),
      permission_service_.get(), log_service_.get(),
      notification_service_.get(), clock_.get());

  audit_service_ = std::make_unique<AuditService>(
      &db_, goods_repo_.get(), reservation_repo_.get(), report_repo_.get(),
      penalty_repo_.get(), user_repo_.get(), permission_service_.get(),
      log_service_.get(), notification_service_.get(), clock_.get());
  penalty_service_ = std::make_unique<PenaltyService>(
      &db_, user_repo_.get(), goods_repo_.get(), penalty_repo_.get(),
      appeal_repo_.get(), log_repo_.get(), permission_service_.get(),
      log_service_.get(), notification_service_.get(), clock_.get());

  return true;
}

void AppContext::SeedDemoDataIfEmpty() {
  if (!user_repo_->FindAll().empty()) {
    return;
  }
  const int64_t now = clock_->NowEpochSeconds();

  // 1. Seed default admin account + two buyer/seller demo accounts
  User admin;
  admin.phone = "13800138000";
  admin.nickname = "系统管理员";
  admin.password_hash = HashPassword("admin123");
  admin.role = UserRole::kAdmin;
  admin.status = AccountStatus::kActive;
  admin.registered_at = now - 86400 * 30;
  auto admin_id = user_repo_->Insert(admin);
  admin.id = *admin_id.data;

  auto alice = auth_service_->Register("13800138001", "林小满", "123456");
  auto bob = auth_service_->Register("13800138002", "陈同学", "123456");
  if (!alice.ok || !bob.ok) return;

  // 2. Seed two-level categories (REQ-018)
  auto c_digital = category_service_->CreateCategory(admin, "数码电子", 0);
  auto c_books = category_service_->CreateCategory(admin, "教材书籍", 0);
  auto c_life = category_service_->CreateCategory(admin, "生活日用", 0);

  auto c_phone = category_service_->CreateCategory(admin, "手机平板", c_digital.data->id);
  auto c_laptop = category_service_->CreateCategory(admin, "电脑外设", c_digital.data->id);
  auto c_csbook = category_service_->CreateCategory(admin, "计算机教材", c_books.data->id);
  auto c_bike = category_service_->CreateCategory(admin, "代步单车", c_life.data->id);

  // 3. Seed realistic goods across multiple states for immediate GUI demo
  auto g1 = goods_service_->CreateGoods(
      *alice.data, c_laptop.data->id, "罗技 MX Master 3S 无线鼠标",
      "自用半年，功能完好无双击，带原装接收器与充电线，支持当面验货。",
      360.0, "九成新", "仙林校区", {"img/mouse.png"}, true);
  if (g1.ok) {
    audit_service_->ReviewGoods(admin, g1.data->id, true, "信息完整，准予上架");
  }

  auto g2 = goods_service_->CreateGoods(
      *alice.data, c_csbook.data->id, "深入理解计算机系统 CSAPP（原书第3版）",
      "几乎全新，仅有少量铅笔笔记，附带整理好的实验复习提纲。",
      68.0, "九五新", "鼓楼校区", {"img/csapp.png"}, true);
  if (g2.ok) {
    audit_service_->ReviewGoods(admin, g2.data->id, true, "核验通过");
  }

  auto g3 = goods_service_->CreateGoods(
      *bob.data, c_phone.data->id, "iPad Air 5 64G 星光色 + Apple Pencil",
      "2024 年购入，电池健康 94%，贴类纸膜，适合课堂记笔记。",
      2680.0, "九成新", "仙林校区", {"img/ipad.png"}, true);
  if (g3.ok) {
    audit_service_->ReviewGoods(admin, g3.data->id, true, "成色描述清晰");
  }

  auto g4 = goods_service_->CreateGoods(
      *bob.data, c_bike.data->id, "捷安特校园通勤折叠车",
      "变速顺滑，刚换新刹车片，送车锁与打气筒，毕业低价出。",
      420.0, "八成新", "仙林校区", {"img/bike.png"}, true);
  // Leave g4 in PENDING_REVIEW so Admin Goods Audit tab has a ready item!
  (void)g4;

  // Create one active reservation & one completed order for rich stats/views
  if (g3.ok) {
    auto g3_fresh = goods_service_->FindById(g3.data->id);
    if (g3_fresh.has_value()) {
      reservation_service_->Reserve(*alice.data, g3_fresh->id, "DEMO-REQ-001",
                                    g3_fresh->version, "请问明天下午图书馆方便看货吗？");
    }
  }
}

}  // namespace secondhand
