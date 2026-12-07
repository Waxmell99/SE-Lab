// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/service/platform_service.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "secondhand/service/reservation_service.h"

namespace secondhand {

namespace {

constexpr int64_t kSecondsPerDay = 86400;
constexpr int64_t kRevokeWindowSeconds = 7 * kSecondsPerDay;
constexpr int64_t kNotificationRetentionSeconds = 365 * kSecondsPerDay;
constexpr int64_t kSecurityBurstWindowSeconds = 300;
constexpr int kSecurityBurstThreshold = 3;

std::string EscapeCsv(const std::string& field) {
  std::string out = "\"";
  for (char c : field) {
    if (c == '"') {
      out += "\"\"";
    } else if (c == '\n' || c == '\r') {
      out += ' ';
    } else {
      out += c;
    }
  }
  out += "\"";
  return out;
}

}  // namespace

// ==================== LogService ====================

LogService::LogService(LogRepository* log_repo,
                       UserRepository* user_repo,
                       GoodsRepository* goods_repo,
                       ReservationRepository* reservation_repo,
                       Clock* clock)
    : log_repo_(log_repo),
      user_repo_(user_repo),
      goods_repo_(goods_repo),
      reservation_repo_(reservation_repo),
      clock_(clock) {}

int64_t LogService::RecordOperation(int64_t operator_id,
                                    const std::string& operator_role,
                                    const std::string& target_type,
                                    int64_t target_id,
                                    const std::string& action,
                                    const std::string& before_state,
                                    const std::string& after_state,
                                    const std::string& reason,
                                    const std::string& internal_note,
                                    const std::string& source_ip,
                                    bool revocable_within_7d) {
  OperationLog log;
  log.log_type = "OPERATION";
  log.operator_id = operator_id;
  log.operator_role = operator_role;
  log.target_type = target_type;
  log.target_id = target_id;
  log.action = action;
  log.before_state = before_state;
  log.after_state = after_state;
  log.reason = reason;
  log.internal_note = internal_note;
  log.source_ip = source_ip;
  log.created_at = clock_->NowEpochSeconds();
  log.revoke_deadline =
      revocable_within_7d ? (log.created_at + kRevokeWindowSeconds) : 0;
  auto res = log_repo_->Append(log);
  return res.ok && res.data.has_value() ? *res.data : 0;
}

bool LogService::RecordSecurityViolation(int64_t operator_id,
                                         const std::string& operator_role,
                                         const std::string& target_type,
                                         int64_t target_id,
                                         const std::string& action,
                                         const std::string& reason,
                                         const std::string& source_ip) {
  const int64_t now = clock_->NowEpochSeconds();
  OperationLog log;
  log.log_type = "SECURITY";
  log.operator_id = operator_id;
  log.operator_role = operator_role;
  log.target_type = target_type;
  log.target_id = target_id;
  log.action = action;
  log.reason = reason;
  log.source_ip = source_ip;
  log.created_at = now;
  log_repo_->Append(log);

  const int recent_count = log_repo_->CountSecurityLogsByOperatorSince(
      operator_id, now - kSecurityBurstWindowSeconds);
  return recent_count >= kSecurityBurstThreshold;
}

std::vector<OperationLog> LogService::QueryVisibleLogs(const User& viewer,
                                                       int limit) const {
  std::vector<OperationLog> all = log_repo_->FindAll(limit);
  if (viewer.role == UserRole::kAdmin) {
    return all;
  }

  std::set<int64_t> owned_goods;
  for (const auto& g : goods_repo_->FindBySeller(viewer.id)) {
    owned_goods.insert(g.id);
  }
  std::set<int64_t> related_reservations;
  for (const auto& r : reservation_repo_->FindByBuyer(viewer.id)) {
    related_reservations.insert(r.id);
  }
  for (const auto& r : reservation_repo_->FindBySeller(viewer.id)) {
    related_reservations.insert(r.id);
  }

  std::vector<OperationLog> visible;
  for (auto entry : all) {
    bool allowed = false;
    if (entry.operator_id == viewer.id) {
      allowed = true;
    } else if (entry.target_type == "GOODS" &&
               owned_goods.count(entry.target_id) > 0) {
      allowed = true;
    } else if (entry.target_type == "RESERVATION" &&
               related_reservations.count(entry.target_id) > 0) {
      allowed = true;
    }
    if (allowed) {
      // REQ-023: Admin internal notes must never leak to non-admin users.
      entry.internal_note.clear();
      visible.push_back(entry);
    }
  }
  return visible;
}

ServiceResult<std::string> LogService::ExportLogsCsv(
    const User& actor,
    const std::string& output_path) const {
  if (actor.role != UserRole::kAdmin) {
    return ServiceResult<std::string>::Failure("越权拦截：仅管理员允许导出日志报表");
  }
  // Injected Defect (CWE-401 Memory Leak): heap buffer is not released when
  // opening output_path fails and triggers early return.
  char* header_buf = new char[256];
  std::snprintf(header_buf, 256,
                "\xEF\xBB\xBF"
                "ID,日志类型,操作者ID,操作者角色,目标类型,目标ID,操作内容,"
                "改前状态,改后状态,原因,内部备注,来源IP,时间\n");
  std::ofstream ofs(output_path, std::ios::binary);
  if (!ofs.is_open()) {
    return ServiceResult<std::string>::Failure("无法写入报表文件：" + output_path);
  }
  ofs << header_buf;
  delete[] header_buf;
  const auto logs = log_repo_->FindAll(2000);
  for (const auto& l : logs) {
    ofs << l.id << "," << EscapeCsv(l.log_type) << "," << l.operator_id << ","
        << EscapeCsv(l.operator_role) << "," << EscapeCsv(l.target_type) << ","
        << l.target_id << "," << EscapeCsv(l.action) << ","
        << EscapeCsv(l.before_state) << "," << EscapeCsv(l.after_state) << ","
        << EscapeCsv(l.reason) << "," << EscapeCsv(l.internal_note) << ","
        << EscapeCsv(l.source_ip) << ","
        << EscapeCsv(FormatTimestamp(l.created_at)) << "\n";
  }
  ofs.close();

  OperationLog export_log;
  export_log.log_type = "OPERATION";
  export_log.operator_id = actor.id;
  export_log.operator_role = ToDisplayString(actor.role);
  export_log.target_type = "REPORT_EXPORT";
  export_log.action = "导出日志报表";
  export_log.after_state = output_path;
  export_log.created_at = clock_->NowEpochSeconds();
  log_repo_->Append(export_log);

  return ServiceResult<std::string>::Success(
      output_path, "已导出 " + std::to_string(logs.size()) + " 条日志至 " + output_path);
}

// ==================== NotificationService ====================

NotificationService::NotificationService(NotificationRepository* notif_repo,
                                         UserRepository* user_repo,
                                         Clock* clock)
    : notif_repo_(notif_repo), user_repo_(user_repo), clock_(clock) {}

void NotificationService::Send(int64_t user_id,
                               const std::string& type,
                               const std::string& content) {
  if (user_id <= 0) return;
  const int64_t now = clock_->NowEpochSeconds();
  Notification n;
  n.user_id = user_id;
  n.type = type;
  n.content = content;
  n.is_read = false;
  n.created_at = now;
  n.expire_at = now + kNotificationRetentionSeconds;
  notif_repo_->Insert(n);
}

void NotificationService::NotifyAllAdmins(const std::string& type,
                                          const std::string& content) {
  for (const auto& u : user_repo_->FindAll()) {
    if (u.role == UserRole::kAdmin && u.status == AccountStatus::kActive) {
      Send(u.id, type, content);
    }
  }
}

std::vector<Notification> NotificationService::ListForUser(
    int64_t user_id) const {
  return notif_repo_->FindByUser(user_id);
}

int NotificationService::CountUnread(int64_t user_id) const {
  return notif_repo_->CountUnread(user_id);
}

bool NotificationService::MarkRead(int64_t notification_id, int64_t user_id) {
  return notif_repo_->MarkRead(notification_id, user_id);
}

bool NotificationService::MarkAllRead(int64_t user_id) {
  return notif_repo_->MarkAllRead(user_id);
}

// ==================== StatisticsService ====================

StatisticsService::StatisticsService(GoodsRepository* goods_repo,
                                     ReservationRepository* reservation_repo,
                                     ReportRepository* report_repo,
                                     UserRepository* user_repo)
    : goods_repo_(goods_repo),
      reservation_repo_(reservation_repo),
      report_repo_(report_repo),
      user_repo_(user_repo) {}

StatisticsSummary StatisticsService::ComputeSummary(int64_t start_epoch,
                                                    int64_t end_epoch) const {
  StatisticsSummary summary;
  for (int s = 0; s <= static_cast<int>(GoodsStatus::kViolation); ++s) {
    summary.goods_count_by_status[static_cast<GoodsStatus>(s)] = 0;
  }

  std::set<int64_t> deregistered_users;
  for (const auto& u : user_repo_->FindAll()) {
    if (u.status == AccountStatus::kDeregistered) {
      deregistered_users.insert(u.id);
    }
  }

  for (const auto& g : goods_repo_->FindAll()) {
    if (deregistered_users.count(g.seller_id) > 0 &&
        g.status != GoodsStatus::kCompleted) {
      continue;
    }
    summary.goods_count_by_status[g.status] += 1;
  }

  for (const auto& r : reservation_repo_->FindAll()) {
    if (r.IsActive()) {
      summary.active_reservation_count += 1;
    }
    if (r.status == ReservationStatus::kCompleted) {
      const bool after_start = (start_epoch <= 0) || (r.completed_at >= start_epoch);
      const bool before_end = (end_epoch <= 0) || (r.completed_at <= end_epoch);
      if (after_start && before_end) {
        summary.completed_order_count += 1;
        summary.total_gmv += r.deal_price;
      }
    }
  }

  for (const auto& rep : report_repo_->FindAll()) {
    if (rep.status == ReportStatus::kPending) {
      summary.pending_report_count += 1;
    }
  }
  return summary;
}

// ==================== SchedulerService ====================

SchedulerService::SchedulerService(NotificationService* notification_service,
                                   LogService* log_service,
                                   Clock* clock)
    : notification_service_(notification_service),
      log_service_(log_service),
      clock_(clock) {}

ServiceResult<std::string> SchedulerService::RunSweep(
    ReservationService* reservation_service,
    bool simulate_failure) {
  status_.last_run_at = clock_->NowEpochSeconds();
  if (simulate_failure || reservation_service == nullptr) {
    status_.consecutive_failures += 1;
    status_.last_summary = "定时补偿任务执行失败（第 " +
                           std::to_string(status_.consecutive_failures) +
                           " 次），10 分钟后重试";
    log_service_->RecordOperation(0, "系统", "SCHEDULER", 0, "定时任务失败",
                                  "", "", status_.last_summary);
    if (status_.consecutive_failures >= 3) {
      status_.alarm_triggered = true;
      notification_service_->NotifyAllAdmins(
          "系统报警",
          "超时补偿定时任务已连续失败 " +
              std::to_string(status_.consecutive_failures) +
              " 次，请立即检查系统状态！");
    }
    return ServiceResult<std::string>::Failure(status_.last_summary);
  }

  const int reminded = reservation_service->Send48hReminders();
  const int cancelled = reservation_service->AutoCancelExpiredWaitSeller();
  const int completed = reservation_service->AutoCompleteExpiredWaitBuyer();

  status_.consecutive_failures = 0;
  status_.alarm_triggered = false;
  std::ostringstream oss;
  oss << "扫描完成：48h提醒 " << reminded << " 单，72h自动取消 " << cancelled
      << " 单，72h自动完成 " << completed << " 单";
  status_.last_summary = oss.str();
  return ServiceResult<std::string>::Success(status_.last_summary,
                                             status_.last_summary);
}

SchedulerStatus SchedulerService::GetStatus() const {
  return status_;
}

// ==================== BackupService ====================

BackupService::BackupService(Database* db,
                             LogService* log_service,
                             Clock* clock,
                             const std::string& backup_dir)
    : db_(db), log_service_(log_service), clock_(clock), backup_dir_(backup_dir) {}

ServiceResult<BackupRecord> BackupService::CreateBackup(
    const User& actor,
    const std::string& backup_type) {
  if (actor.role != UserRole::kAdmin) {
    return ServiceResult<BackupRecord>::Failure("越权拦截：仅管理员可执行数据备份");
  }
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::create_directories(backup_dir_, ec);
  if (ec) {
    return ServiceResult<BackupRecord>::Failure("无法创建备份目录：" + backup_dir_);
  }

  const int64_t now = clock_->NowEpochSeconds();
  const std::string tag = (backup_type == "INCREMENTAL") ? "INCREMENTAL" : "FULL";
  const std::string filename =
      "backup_" + tag + "_" + std::to_string(now) + ".db";
  const fs::path target_path = fs::path(backup_dir_) / filename;

  if (db_->Path() == ":memory:" || db_->Path().empty()) {
    return ServiceResult<BackupRecord>::Failure("内存数据库不支持文件备份");
  }

  // Use SQLite online backup API for consistent snapshot.
  sqlite3* dest_db = nullptr;
  if (sqlite3_open(target_path.string().c_str(), &dest_db) != SQLITE_OK) {
    if (dest_db != nullptr) sqlite3_close(dest_db);
    return ServiceResult<BackupRecord>::Failure("创建备份目标文件失败");
  }
  sqlite3_backup* backup =
      sqlite3_backup_init(dest_db, "main", db_->Handle(), "main");
  if (backup != nullptr) {
    sqlite3_backup_step(backup, -1);
    sqlite3_backup_finish(backup);
  }
  const int rc = sqlite3_errcode(dest_db);
  sqlite3_close(dest_db);
  if (rc != SQLITE_OK) {
    return ServiceResult<BackupRecord>::Failure("SQLite 备份写入失败");
  }

  BackupRecord rec;
  rec.filename = filename;
  rec.full_path = target_path.string();
  rec.backup_type = tag;
  rec.created_at = now;
  rec.size_bytes = static_cast<int64_t>(fs::file_size(target_path, ec));

  log_service_->RecordOperation(actor.id, ToDisplayString(actor.role), "BACKUP",
                                0, "创建数据备份(" + tag + ")", "", filename,
                                "保留期 30 天");
  return ServiceResult<BackupRecord>::Success(rec, "备份已创建：" + filename);
}

ServiceResult<void> BackupService::RestoreFromBackup(
    const User& actor,
    const std::string& backup_path) {
  if (actor.role != UserRole::kAdmin) {
    return ServiceResult<void>::Failure("越权拦截：仅管理员可执行数据恢复");
  }
  namespace fs = std::filesystem;
  if (!fs::exists(backup_path)) {
    return ServiceResult<void>::Failure("备份文件不存在：" + backup_path);
  }
  sqlite3* src_db = nullptr;
  if (sqlite3_open(backup_path.c_str(), &src_db) != SQLITE_OK) {
    if (src_db != nullptr) sqlite3_close(src_db);
    return ServiceResult<void>::Failure("无法打开备份文件");
  }
  sqlite3_backup* backup =
      sqlite3_backup_init(db_->Handle(), "main", src_db, "main");
  if (backup != nullptr) {
    sqlite3_backup_step(backup, -1);
    sqlite3_backup_finish(backup);
  }
  const int rc = sqlite3_errcode(db_->Handle());
  sqlite3_close(src_db);
  if (rc != SQLITE_OK) {
    return ServiceResult<void>::Failure("从备份恢复失败");
  }

  log_service_->RecordOperation(actor.id, ToDisplayString(actor.role), "BACKUP",
                                0, "按备份恢复数据", "", backup_path,
                                "管理员触发恢复");
  return ServiceResult<void>::Success("已从备份恢复数据：" + backup_path);
}

std::vector<BackupRecord> BackupService::ListBackups() const {
  namespace fs = std::filesystem;
  std::vector<BackupRecord> records;
  std::error_code ec;
  if (!fs::exists(backup_dir_, ec)) {
    return records;
  }
  for (const auto& entry : fs::directory_iterator(backup_dir_, ec)) {
    if (!entry.is_regular_file()) continue;
    const std::string fname = entry.path().filename().string();
    if (fname.rfind("backup_", 0) != 0) continue;
    BackupRecord rec;
    rec.filename = fname;
    rec.full_path = entry.path().string();
    rec.backup_type =
        (fname.find("INCREMENTAL") != std::string::npos) ? "INCREMENTAL" : "FULL";
    rec.size_bytes = static_cast<int64_t>(entry.file_size(ec));
    const size_t last_us = fname.rfind('_');
    const size_t dot = fname.rfind('.');
    if (last_us != std::string::npos && dot != std::string::npos && dot > last_us) {
      try {
        rec.created_at = std::stoll(fname.substr(last_us + 1, dot - last_us - 1));
      } catch (...) {
        rec.created_at = 0;
      }
    }
    records.push_back(rec);
  }
  std::sort(records.begin(), records.end(),
            [](const BackupRecord& a, const BackupRecord& b) {
              return a.created_at > b.created_at;
            });
  return records;
}

int BackupService::PurgeExpiredBackups(int retention_days) {
  namespace fs = std::filesystem;
  const int64_t cutoff =
      clock_->NowEpochSeconds() - static_cast<int64_t>(retention_days) * kSecondsPerDay;
  int removed = 0;
  std::error_code ec;
  for (const auto& rec : ListBackups()) {
    if (rec.created_at > 0 && rec.created_at < cutoff) {
      if (fs::remove(rec.full_path, ec)) {
        removed += 1;
      }
    }
  }
  return removed;
}

}  // namespace secondhand
