// Copyright 2026 SE-Lab Second-Hand Trading System
#ifndef SECONDHAND_GUI_APP_GUI_H_
#define SECONDHAND_GUI_APP_GUI_H_

#include <cstdint>
#include <optional>
#include <string>

#include "imgui/imgui.h"
#include "secondhand/domain/entities.h"
#include "secondhand/service/app_context.h"

namespace secondhand {

// Shared styling and custom widgets aligned with Lab 2 UI design specification
// (primary brand green #0E7C66, rounded white cards, semantic status badges).
namespace ui {

void ApplyBrandTheme();
ImVec4 ColorForGoodsStatus(GoodsStatus status);
ImVec4 ColorForReservationStatus(ReservationStatus status);
ImVec4 ColorForReportStatus(ReportStatus status);
void DrawStatusBadge(const char* label, const ImVec4& color);
void DrawSectionHeader(const char* title, const char* subtitle = nullptr);
void DrawMetricCard(const char* label, const char* value, const ImVec4& accent_color);

}  // namespace ui

// Top-level Dear ImGui desktop application controller.
class SecondHandGuiApp {
 public:
  explicit SecondHandGuiApp(AppContext* ctx);

  // Renders one complete frame covering auth, buyer/seller workbench, or admin console.
  void RenderFrame();

 private:
  enum class BuyerTab {
    kMarket = 0,
    kPublish = 1,
    kMyGoods = 2,
    kMyReservations = 3,
    kSellerReservations = 4,
    kMessages = 5,
    kAccount = 6,
  };

  enum class AdminTab {
    kGoodsAudit = 0,
    kReportQueue = 1,
    kPenaltyAppeal = 2,
    kCategorySystem = 3,
    kLogStatistics = 4,
  };

  void ShowToast(const std::string& msg, bool is_error);
  void RefreshCurrentUser();

  // Sub-views implemented in dedicated compilation units for modularity.
  void RenderAuthScreen();
  void RenderBuyerSellerShell();
  void RenderMarketTab();
  void RenderGoodsDetailModal();
  void RenderPublishTab();
  void RenderMyGoodsTab();
  void RenderEditGoodsModal();
  void RenderMyReservationsTab();
  void RenderSellerReservationsTab();
  void RenderMessagesTab();
  void RenderAccountTab();

  void RenderAdminShell();
  void RenderAdminGoodsAuditTab();
  void RenderAdminReportQueueTab();
  void RenderAdminPenaltyAppealTab();
  void RenderAdminCategorySystemTab();
  void RenderAdminLogStatisticsTab();

  AppContext* ctx_;
  std::optional<User> current_user_;
  bool guest_mode_ = false;
  BuyerTab buyer_tab_ = BuyerTab::kMarket;
  AdminTab admin_tab_ = AdminTab::kGoodsAudit;

  // Global toast banner state
  std::string toast_message_;
  bool toast_is_error_ = false;
  int toast_frames_left_ = 0;

  // Auth form buffers
  int auth_mode_ = 0;  // 0=login, 1=register, 2=reset_password
  char login_phone_[32] = "13800138001";
  char login_password_[64] = "123456";
  char reg_phone_[32] = "";
  char reg_nickname_[64] = "";
  char reg_password_[64] = "";
  char reset_phone_[32] = "";
  char reset_code_[16] = "";
  char reset_new_password_[64] = "";
  std::string latest_mock_sms_;

  // Search filter buffers
  char search_keywords_[128] = "";
  int search_cat_index_ = 0;
  float search_min_price_ = 0.0f;
  float search_max_price_ = 0.0f;
  int search_condition_idx_ = 0;
  char search_location_[64] = "";
  int search_sort_idx_ = 0;
  int search_page_ = 1;

  // Selected goods detail & reservation state (stores page_version for REQ-015)
  int64_t detail_goods_id_ = 0;
  int detail_page_version_ = 0;
  char reserve_message_[256] = "";
  char report_desc_[256] = "";
  int report_reason_idx_ = 0;
  bool open_detail_modal_ = false;
  bool open_report_popup_ = false;

  // Publish goods form buffers
  char pub_title_[128] = "";
  char pub_desc_[512] = "";
  float pub_price_ = 100.0f;
  int pub_condition_idx_ = 1;
  char pub_location_[64] = "鼓楼校区";
  char pub_images_[256] = "img/demo_item.png";
  int pub_category_idx_ = 0;

  // Edit goods modal buffers
  int64_t edit_goods_id_ = 0;
  double edit_original_price_ = 0.0;
  char edit_title_[128] = "";
  char edit_desc_[512] = "";
  float edit_price_ = 0.0f;
  int edit_condition_idx_ = 0;
  char edit_location_[64] = "";
  int edit_category_idx_ = 0;
  bool open_edit_modal_ = false;

  // Reservation action buffers
  int64_t action_res_id_ = 0;
  char meeting_time_[64] = "明天 15:00";
  char meeting_place_[128] = "南大仙林图书馆一楼";
  char reject_reason_[128] = "临时决定暂不出售";
  char dispute_desc_[256] = "";

  // Appeal form buffers
  int64_t appeal_goods_id_ = 0;
  int64_t appeal_penalty_id_ = 0;
  char appeal_reason_[256] = "";

  // Admin action buffers
  char audit_opinion_[256] = "";
  char report_handle_reason_[256] = "";
  char report_internal_note_[256] = "";
  int penalty_user_id_input_ = 2;
  int penalty_type_idx_ = 0;
  char penalty_reason_[256] = "";
  char revoke_reason_[256] = "";
  char new_cat_name_[64] = "";
  int new_cat_parent_idx_ = 0;
  char export_csv_path_[256] = "operation_logs_export.csv";
};

}  // namespace secondhand

#endif  // SECONDHAND_GUI_APP_GUI_H_
