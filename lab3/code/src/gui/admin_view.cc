// Copyright 2026 SE-Lab Second-Hand Trading System
#include <cinttypes>
#include <cstdio>
#include <string>
#include <vector>

#include "secondhand/gui/app_gui.h"

#include "secondhand/common/clock.h"

namespace secondhand {

void SecondHandGuiApp::RenderAdminShell() {
  ImGui::BeginChild("AdminNav", ImVec2(215.0f, 0.0f), ImGuiChildFlags_Borders);
  ImGui::TextColored(ImVec4(0.055f, 0.486f, 0.400f, 1.0f), "拾物集 · 管理员后台");
  ImGui::Separator();
  ImGui::Text("管理员：%s", current_user_->DisplayNickname().c_str());
  ImGui::TextDisabled("不参与买卖，负责治理与审计");
  ImGui::Spacing();
  ImGui::Separator();

  auto nav = [&](const char* label, AdminTab tab) {
    if (ImGui::Selectable(label, admin_tab_ == tab, 0, ImVec2(0, 32))) {
      admin_tab_ = tab;
    }
  };
  ImGui::TextDisabled("内容治理");
  nav("商品审核队列", AdminTab::kGoodsAudit);
  nav("举报处理中心", AdminTab::kReportQueue);
  nav("处罚、申诉与撤回", AdminTab::kPenaltyAppeal);
  ImGui::Spacing();
  ImGui::TextDisabled("运营配置与审计");
  nav("分类、备份与定时任务", AdminTab::kCategorySystem);
  nav("统计看板与操作日志", AdminTab::kLogStatistics);

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
  if (ImGui::Button("退出管理后台", ImVec2(-1, 32))) {
    current_user_.reset();
    guest_mode_ = false;
  }
  ImGui::PopStyleColor();
  ImGui::EndChild();

  ImGui::SameLine();

  ImGui::BeginChild("AdminMain", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
  switch (admin_tab_) {
    case AdminTab::kGoodsAudit:
      RenderAdminGoodsAuditTab();
      break;
    case AdminTab::kReportQueue:
      RenderAdminReportQueueTab();
      break;
    case AdminTab::kPenaltyAppeal:
      RenderAdminPenaltyAppealTab();
      break;
    case AdminTab::kCategorySystem:
      RenderAdminCategorySystemTab();
      break;
    case AdminTab::kLogStatistics:
      RenderAdminLogStatisticsTab();
      break;
  }
  ImGui::EndChild();
}

void SecondHandGuiApp::RenderAdminGoodsAuditTab() {
  ui::DrawSectionHeader("商品审核队列", "驳回须填审核意见，通过后立即上架（REQ-022）");
  ImGui::InputText("审核意见（驳回必填）", audit_opinion_, sizeof(audit_opinion_));
  ImGui::Spacing();

  const auto pending = ctx_->goods_service()->ListByStatus(GoodsStatus::kPendingReview);
  if (pending.empty()) {
    ImGui::TextDisabled("当前没有待审核商品。");
    return;
  }
  if (ImGui::BeginTable("AuditTable", 6,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 50);
    ImGui::TableSetupColumn("标题与描述", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("价格", ImGuiTableColumnFlags_WidthFixed, 80);
    ImGui::TableSetupColumn("成色/地点", ImGuiTableColumnFlags_WidthFixed, 130);
    ImGui::TableSetupColumn("卖家ID", ImGuiTableColumnFlags_WidthFixed, 65);
    ImGui::TableSetupColumn("操作", ImGuiTableColumnFlags_WidthFixed, 170);
    ImGui::TableHeadersRow();

    for (const auto& g : pending) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Text("#%" PRId64, g.id);
      ImGui::TableNextColumn();
      ImGui::Text("%s", g.title.c_str());
      ImGui::TextDisabled("%s", g.description.c_str());
      ImGui::TableNextColumn();
      ImGui::Text("¥%.2f", g.price);
      ImGui::TableNextColumn();
      ImGui::Text("%s / %s", g.condition.c_str(), g.location.c_str());
      ImGui::TableNextColumn();
      ImGui::Text("#%" PRId64, g.seller_id);
      ImGui::TableNextColumn();
      ImGui::PushID(static_cast<int>(g.id));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (ImGui::SmallButton("审核通过")) {
        auto r = ctx_->audit_service()->ReviewGoods(
            *current_user_, g.id, true,
            audit_opinion_[0] != '\0' ? audit_opinion_ : "审核通过");
        ShowToast(r.message, !r.ok);
      }
      ImGui::SameLine();
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.84f, 0.25f, 0.20f, 1.0f));
      if (ImGui::SmallButton("驳回")) {
        auto r = ctx_->audit_service()->ReviewGoods(*current_user_, g.id, false,
                                                    audit_opinion_);
        ShowToast(r.message, !r.ok);
      }
      ImGui::PopStyleColor(2);
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}

void SecondHandGuiApp::RenderAdminReportQueueTab() {
  ui::DrawSectionHeader("举报处理中心",
                        "判违规将原子联动终止在途预约并记卖家违规（REQ-016 / REQ-022）");
  ImGui::InputText("处理原因（必填）", report_handle_reason_,
                   sizeof(report_handle_reason_));
  ImGui::InputText("管理员内部备注（买家不可见）", report_internal_note_,
                   sizeof(report_internal_note_));
  ImGui::Spacing();

  const auto reports = ctx_->audit_service()->ListAllReports();
  if (reports.empty()) {
    ImGui::TextDisabled("暂无举报记录。");
    return;
  }
  if (ImGui::BeginTable("ReportTable", 6,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 45);
    ImGui::TableSetupColumn("举报对象", ImGuiTableColumnFlags_WidthFixed, 100);
    ImGui::TableSetupColumn("理由与说明", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthFixed, 95);
    ImGui::TableSetupColumn("处理结果", ImGuiTableColumnFlags_WidthFixed, 150);
    ImGui::TableSetupColumn("操作", ImGuiTableColumnFlags_WidthFixed, 210);
    ImGui::TableHeadersRow();

    for (const auto& rep : reports) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Text("#%" PRId64, rep.id);
      ImGui::TableNextColumn();
      ImGui::Text("%s#%" PRId64, rep.target_type.c_str(),
                  rep.target_id);
      ImGui::TableNextColumn();
      ImGui::Text("[%s] %s", rep.reason.c_str(), rep.description.c_str());
      ImGui::TableNextColumn();
      ui::DrawStatusBadge(ToDisplayString(rep.status).c_str(),
                          ui::ColorForReportStatus(rep.status));
      ImGui::TableNextColumn();
      ImGui::TextDisabled("%s", rep.result.empty() ? "-" : rep.result.c_str());
      ImGui::TableNextColumn();
      ImGui::PushID(static_cast<int>(rep.id));
      if (rep.status == ReportStatus::kPending) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        if (ImGui::SmallButton("不受理")) {
          auto r = ctx_->audit_service()->HandleReport(
              *current_user_, rep.id, ReportStatus::kClosed,
              report_handle_reason_, report_internal_note_);
          ShowToast(r.message, !r.ok);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("警告")) {
          auto r = ctx_->audit_service()->HandleReport(
              *current_user_, rep.id, ReportStatus::kWarned,
              report_handle_reason_, report_internal_note_);
          ShowToast(r.message, !r.ok);
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.84f, 0.16f, 0.16f, 1.0f));
        if (ImGui::SmallButton("判违规")) {
          auto r = ctx_->audit_service()->HandleReport(
              *current_user_, rep.id, ReportStatus::kViolated,
              report_handle_reason_, report_internal_note_);
          ShowToast(r.message, !r.ok);
        }
        ImGui::PopStyleColor(2);
      } else {
        ImGui::TextDisabled("已结案");
      }
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}

void SecondHandGuiApp::RenderAdminPenaltyAppealTab() {
  ui::DrawSectionHeader("处罚、申诉复核与误操作撤回",
                        "REQ-005 封号不强下已预约商品；REQ-031 7天撤回");

  // Issue Penalty Form
  ImGui::BeginChild("IssuePenaltyBox", ImVec2(0, 95), ImGuiChildFlags_Borders);
  ImGui::Text("下发用户处罚：");
  ImGui::SetNextItemWidth(100);
  ImGui::InputInt("目标用户ID", &penalty_user_id_input_);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(120);
  const char* ptypes[] = {"警告", "封号"};
  ImGui::Combo("类型", &penalty_type_idx_, ptypes, 2);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(260);
  ImGui::InputText("处罚原因", penalty_reason_, sizeof(penalty_reason_));
  ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
  if (ImGui::Button("执行处罚")) {
    auto r = ctx_->penalty_service()->IssuePenalty(
        *current_user_, penalty_user_id_input_,
        penalty_type_idx_ == 1 ? PenaltyType::kBan : PenaltyType::kWarning,
        penalty_reason_);
    ShowToast(r.message, !r.ok);
  }
  ImGui::PopStyleColor();
  ImGui::EndChild();

  ImGui::Spacing();
  if (ImGui::BeginTabBar("PenaltySubTabs")) {
    if (ImGui::BeginTabItem("申诉复核队列")) {
      const auto appeals = ctx_->penalty_service()->ListAllAppeals();
      if (ImGui::BeginTable("AppealsTable", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 45);
        ImGui::TableSetupColumn("申诉人", ImGuiTableColumnFlags_WidthFixed, 75);
        ImGui::TableSetupColumn("关联", ImGuiTableColumnFlags_WidthFixed, 110);
        ImGui::TableSetupColumn("理由", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthFixed, 90);
        ImGui::TableSetupColumn("复核操作", ImGuiTableColumnFlags_WidthFixed, 150);
        ImGui::TableHeadersRow();
        for (const auto& a : appeals) {
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::Text("#%" PRId64, a.id);
          ImGui::TableNextColumn();
          ImGui::Text("用户#%" PRId64, a.user_id);
          ImGui::TableNextColumn();
          if (a.penalty_id > 0) {
            ImGui::Text("处罚#%" PRId64, a.penalty_id);
          } else {
            ImGui::Text("商品#%" PRId64, a.goods_id);
          }
          ImGui::TableNextColumn();
          ImGui::Text("%s", a.reason.c_str());
          ImGui::TableNextColumn();
          ImGui::Text("%s", a.status.c_str());
          ImGui::TableNextColumn();
          ImGui::PushID(static_cast<int>(a.id));
          if (a.status == "PENDING") {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
            if (ImGui::SmallButton("复核通过")) {
              auto r = ctx_->penalty_service()->ReviewAppeal(
                  *current_user_, a.id, true, "复核通过");
              ShowToast(r.message, !r.ok);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("驳回")) {
              auto r = ctx_->penalty_service()->ReviewAppeal(
                  *current_user_, a.id, false, "证据不足，维持原判");
              ShowToast(r.message, !r.ok);
            }
            ImGui::PopStyleColor();
          } else {
            ImGui::TextDisabled("已复核");
          }
          ImGui::PopID();
        }
        ImGui::EndTable();
      }
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("7天内可撤回操作（REQ-031）")) {
      ImGui::InputText("撤回原因", revoke_reason_, sizeof(revoke_reason_));
      const auto logs = ctx_->log_repo()->FindAll(200);
      if (ImGui::BeginTable("RevokeTable", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("日志ID", ImGuiTableColumnFlags_WidthFixed, 60);
        ImGui::TableSetupColumn("动作", ImGuiTableColumnFlags_WidthFixed, 120);
        ImGui::TableSetupColumn("对象", ImGuiTableColumnFlags_WidthFixed, 100);
        ImGui::TableSetupColumn("状态变更", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("操作", ImGuiTableColumnFlags_WidthFixed, 110);
        ImGui::TableHeadersRow();
        for (const auto& l : logs) {
          if (l.revoke_deadline <= 0) continue;
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::Text("#%" PRId64, l.id);
          ImGui::TableNextColumn();
          ImGui::Text("%s", l.action.c_str());
          ImGui::TableNextColumn();
          ImGui::Text("%s#%" PRId64, l.target_type.c_str(),
                      l.target_id);
          ImGui::TableNextColumn();
          ImGui::Text("%s -> %s", l.before_state.c_str(), l.after_state.c_str());
          ImGui::TableNextColumn();
          ImGui::PushID(static_cast<int>(l.id));
          if (l.revoked_at > 0) {
            ImGui::TextDisabled("已撤回");
          } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
            if (ImGui::SmallButton("撤回恢复")) {
              auto r = ctx_->penalty_service()->RevokeAdminOperation(
                  *current_user_, l.id,
                  revoke_reason_[0] != '\0' ? revoke_reason_ : "管理员核实误操作撤回");
              ShowToast(r.message, !r.ok);
            }
            ImGui::PopStyleColor();
          }
          ImGui::PopID();
        }
        ImGui::EndTable();
      }
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
}

void SecondHandGuiApp::RenderAdminCategorySystemTab() {
  ui::DrawSectionHeader("分类维护、数据备份与定时补偿任务",
                        "REQ-018 两级分类、REQ-026 30天备份恢复、REQ-027 定时任务容错");

  // Categories section
  const auto cats = ctx_->category_service()->ListAll();
  std::vector<std::string> parent_labels = {"作为一级分类"};
  std::vector<int64_t> parent_ids = {0};
  for (const auto& c : cats) {
    if (c.level == 1) {
      parent_labels.push_back("归属：" + c.name);
      parent_ids.push_back(c.id);
    }
  }
  if (new_cat_parent_idx_ >= static_cast<int>(parent_labels.size())) {
    new_cat_parent_idx_ = 0;
  }

  ImGui::SetNextItemWidth(160);
  ImGui::InputText("新分类名", new_cat_name_, sizeof(new_cat_name_));
  ImGui::SameLine();
  ImGui::SetNextItemWidth(160);
  if (ImGui::BeginCombo("层级", parent_labels[new_cat_parent_idx_].c_str())) {
    for (int i = 0; i < static_cast<int>(parent_labels.size()); ++i) {
      if (ImGui::Selectable(parent_labels[i].c_str(), new_cat_parent_idx_ == i)) {
        new_cat_parent_idx_ = i;
      }
    }
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
  if (ImGui::Button("添加分类")) {
    auto r = ctx_->category_service()->CreateCategory(
        *current_user_, new_cat_name_, parent_ids[new_cat_parent_idx_]);
    ShowToast(r.message, !r.ok);
    if (r.ok) new_cat_name_[0] = '\0';
  }
  ImGui::PopStyleColor();

  if (ImGui::BeginTable("CatTable", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
    ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 45);
    ImGui::TableSetupColumn("名称", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("层级", ImGuiTableColumnFlags_WidthFixed, 65);
    ImGui::TableSetupColumn("商品数", ImGuiTableColumnFlags_WidthFixed, 65);
    ImGui::TableSetupColumn("操作", ImGuiTableColumnFlags_WidthFixed, 160);
    ImGui::TableHeadersRow();
    for (const auto& c : cats) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Text("#%" PRId64, c.id);
      ImGui::TableNextColumn();
      ImGui::Text("%s%s%s", c.level == 2 ? "  └ " : "", c.name.c_str(),
                  c.enabled ? "" : "（已停用）");
      ImGui::TableNextColumn();
      ImGui::Text("%d级", c.level);
      ImGui::TableNextColumn();
      ImGui::Text("%d", c.goods_count);
      ImGui::TableNextColumn();
      ImGui::PushID(static_cast<int>(c.id));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (ImGui::SmallButton(c.enabled ? "停用" : "启用")) {
        auto r = ctx_->category_service()->UpdateCategory(*current_user_, c.id,
                                                          c.name, !c.enabled);
        ShowToast(r.message, !r.ok);
      }
      ImGui::SameLine();
      if (ImGui::SmallButton("删除")) {
        auto r = ctx_->category_service()->DeleteCategory(*current_user_, c.id);
        ShowToast(r.message, !r.ok);
      }
      ImGui::PopStyleColor();
      ImGui::PopID();
    }
    ImGui::EndTable();
  }

  ImGui::Spacing();
  ImGui::Separator();

  // Scheduler & Backup panel
  const SchedulerStatus st = ctx_->scheduler_service()->GetStatus();
  ImGui::Text("超时补偿定时任务：连续失败 %d 次 | 报警状态：%s",
              st.consecutive_failures, st.alarm_triggered ? "已触发报警" : "正常");
  if (!st.last_summary.empty()) {
    ImGui::TextDisabled("最近执行：%s", st.last_summary.c_str());
  }
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
  if (ImGui::Button("执行一次超时补偿扫描")) {
    auto r = ctx_->scheduler_service()->RunSweep(ctx_->reservation_service(), false);
    ShowToast(r.message, !r.ok);
  }
  ImGui::SameLine();
  if (ImGui::Button("模拟一次任务失败（演练3次报警）")) {
    auto r = ctx_->scheduler_service()->RunSweep(ctx_->reservation_service(), true);
    ShowToast(r.message, !r.ok);
  }
  ImGui::SameLine();
  if (ImGui::Button("创建全量备份")) {
    auto r = ctx_->backup_service()->CreateBackup(*current_user_, "FULL");
    ShowToast(r.message, !r.ok);
  }
  ImGui::SameLine();
  if (ImGui::Button("创建增量备份")) {
    auto r = ctx_->backup_service()->CreateBackup(*current_user_, "INCREMENTAL");
    ShowToast(r.message, !r.ok);
  }
  ImGui::PopStyleColor();

  const auto backups = ctx_->backup_service()->ListBackups();
  if (!backups.empty()) {
    ImGui::TextDisabled("已保存备份（保留 30 天）：");
    for (const auto& b : backups) {
      ImGui::PushID(b.filename.c_str());
      ImGui::BulletText("%s  [%s]  %" PRId64 " B", b.filename.c_str(),
                        b.backup_type.c_str(),
                        b.size_bytes);
      ImGui::SameLine();
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (ImGui::SmallButton("恢复此备份")) {
        auto r = ctx_->backup_service()->RestoreFromBackup(*current_user_,
                                                           b.full_path);
        ShowToast(r.message, !r.ok);
      }
      ImGui::PopStyleColor();
      ImGui::PopID();
    }
  }
}

void SecondHandGuiApp::RenderAdminLogStatisticsTab() {
  ui::DrawSectionHeader("统计汇总与只追加审计日志",
                        "成交额按完成时间与固化成交价计算；取消/拒绝/违规不计入（REQ-024）");
  const StatisticsSummary sum = ctx_->statistics_service()->ComputeSummary();

  char gmv_buf[64];
  std::snprintf(gmv_buf, sizeof(gmv_buf), "¥%.2f", sum.total_gmv);
  ui::DrawMetricCard("累计成交总额 (GMV)", gmv_buf,
                     ImVec4(0.055f, 0.486f, 0.400f, 1.0f));
  ImGui::SameLine();
  ui::DrawMetricCard("已完成订单数", std::to_string(sum.completed_order_count).c_str(),
                     ImVec4(0.486f, 0.227f, 0.929f, 1.0f));
  ImGui::SameLine();
  ui::DrawMetricCard("进行中预约数", std::to_string(sum.active_reservation_count).c_str(),
                     ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
  ImGui::SameLine();
  ui::DrawMetricCard("待处理举报数", std::to_string(sum.pending_report_count).c_str(),
                     ImVec4(0.863f, 0.149f, 0.149f, 1.0f));

  ImGui::Spacing();
  ImGui::Text("各状态商品当前数量：");
  for (const auto& kv : sum.goods_count_by_status) {
    ImGui::SameLine();
    std::string tag = ToDisplayString(kv.first) + ":" + std::to_string(kv.second);
    ui::DrawStatusBadge(tag.c_str(), ui::ColorForGoodsStatus(kv.first));
  }

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::SetNextItemWidth(260);
  ImGui::InputText("导出 CSV 路径", export_csv_path_, sizeof(export_csv_path_));
  ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
  if (ImGui::Button("导出日志报表")) {
    auto r = ctx_->log_service()->ExportLogsCsv(*current_user_, export_csv_path_);
    ShowToast(r.message, !r.ok);
  }
  ImGui::PopStyleColor();

  const auto logs = ctx_->log_service()->QueryVisibleLogs(*current_user_, 200);
  if (ImGui::BeginTable("AdminLogsTable", 7,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY,
                        ImVec2(0, 260))) {
    ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 45);
    ImGui::TableSetupColumn("类型", ImGuiTableColumnFlags_WidthFixed, 75);
    ImGui::TableSetupColumn("操作者", ImGuiTableColumnFlags_WidthFixed, 95);
    ImGui::TableSetupColumn("动作", ImGuiTableColumnFlags_WidthFixed, 120);
    ImGui::TableSetupColumn("状态变更", ImGuiTableColumnFlags_WidthFixed, 150);
    ImGui::TableSetupColumn("原因/备注", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("IP / 时间", ImGuiTableColumnFlags_WidthFixed, 170);
    ImGui::TableHeadersRow();
    for (const auto& l : logs) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Text("#%" PRId64, l.id);
      ImGui::TableNextColumn();
      if (l.log_type == "SECURITY") {
        ui::DrawStatusBadge("安全日志", ImVec4(0.86f, 0.15f, 0.15f, 1.0f));
      } else {
        ImGui::TextDisabled("操作日志");
      }
      ImGui::TableNextColumn();
      ImGui::Text("%s(#%" PRId64 ")", l.operator_role.c_str(),
                  l.operator_id);
      ImGui::TableNextColumn();
      ImGui::Text("%s", l.action.c_str());
      ImGui::TableNextColumn();
      ImGui::Text("%s -> %s", l.before_state.c_str(), l.after_state.c_str());
      ImGui::TableNextColumn();
      ImGui::Text("%s%s", l.reason.c_str(),
                  l.internal_note.empty() ? "" : (" [内部:" + l.internal_note + "]").c_str());
      ImGui::TableNextColumn();
      ImGui::TextDisabled("%s | %s", l.source_ip.c_str(),
                          FormatTimestamp(l.created_at).c_str());
    }
    ImGui::EndTable();
  }
}

}  // namespace secondhand
