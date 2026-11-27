// Copyright 2026 SE-Lab Second-Hand Trading System
#include <cinttypes>
#include <cstdio>
#include <string>
#include <vector>

#include "secondhand/gui/app_gui.h"

#include "secondhand/common/clock.h"
#include "secondhand/common/security.h"

namespace secondhand {

namespace {

const char* kConditionOptions[] = {"不限", "全新", "九五新", "九成新", "八成新", "七成新"};
const char* kSortOptions[] = {"最新发布", "价格从低到高", "价格从高到低", "按成色"};
const char* kSortKeys[] = {"published_desc", "price_asc", "price_desc", "condition"};
const char* kReportReasons[] = {"禁售品", "假信息", "盗图", "重复发布", "辱骂", "其他"};

}  // namespace

void SecondHandGuiApp::RenderBuyerSellerShell() {
  const int unread = current_user_.has_value()
                         ? ctx_->notification_service()->CountUnread(current_user_->id)
                         : 0;

  // Left navigation sidebar
  ImGui::BeginChild("BuyerNav", ImVec2(205.0f, 0.0f), ImGuiChildFlags_Borders);
  ImGui::TextColored(ImVec4(0.055f, 0.486f, 0.400f, 1.0f), "拾物集 · 交易工作台");
  ImGui::Separator();
  if (current_user_.has_value()) {
    ImGui::Text("用户：%s", current_user_->DisplayNickname().c_str());
    ImGui::TextDisabled("身份：%s%s", ToDisplayString(current_user_->role).c_str(),
                        current_user_->IsSeller() ? "（已激活卖家）" : "");
  } else {
    ImGui::Text("当前：游客模式");
    ImGui::TextDisabled("仅浏览已发布商品");
  }
  ImGui::Spacing();
  ImGui::Separator();

  auto nav_item = [&](const char* label, BuyerTab tab, bool enabled = true) {
    if (!enabled) ImGui::BeginDisabled();
    if (ImGui::Selectable(label, buyer_tab_ == tab, 0, ImVec2(0, 30))) {
      buyer_tab_ = tab;
    }
    if (!enabled) ImGui::EndDisabled();
  };

  nav_item("首页检索与逛逛", BuyerTab::kMarket, true);
  nav_item("发布闲置商品", BuyerTab::kPublish, current_user_.has_value());
  nav_item("我的商品管理", BuyerTab::kMyGoods, current_user_.has_value());
  nav_item("我的预约（买家）", BuyerTab::kMyReservations, current_user_.has_value());
  nav_item("卖家预约管理", BuyerTab::kSellerReservations, current_user_.has_value());
  std::string msg_label = "消息中心";
  if (unread > 0) {
    msg_label += " (" + std::to_string(unread) + ")";
  }
  nav_item(msg_label.c_str(), BuyerTab::kMessages, current_user_.has_value());
  nav_item("账号 / 举报 / 日志", BuyerTab::kAccount, current_user_.has_value());

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
  if (ImGui::Button(current_user_.has_value() ? "退出登录" : "返回登录页",
                    ImVec2(-1, 32))) {
    current_user_.reset();
    guest_mode_ = false;
  }
  ImGui::PopStyleColor();
  ImGui::EndChild();

  ImGui::SameLine();

  // Main content panel
  ImGui::BeginChild("BuyerMain", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
  switch (buyer_tab_) {
    case BuyerTab::kMarket:
      RenderMarketTab();
      break;
    case BuyerTab::kPublish:
      RenderPublishTab();
      break;
    case BuyerTab::kMyGoods:
      RenderMyGoodsTab();
      break;
    case BuyerTab::kMyReservations:
      RenderMyReservationsTab();
      break;
    case BuyerTab::kSellerReservations:
      RenderSellerReservationsTab();
      break;
    case BuyerTab::kMessages:
      RenderMessagesTab();
      break;
    case BuyerTab::kAccount:
      RenderAccountTab();
      break;
  }
  RenderGoodsDetailModal();
  RenderEditGoodsModal();
  ImGui::EndChild();
}

void SecondHandGuiApp::RenderMarketTab() {
  ui::DrawSectionHeader("首页商品检索", "仅展示已发布商品；多条件为且，多关键词为或");

  const auto categories = ctx_->category_service()->ListAll();
  std::vector<std::string> cat_labels = {"全部分类"};
  std::vector<int64_t> cat_ids = {0};
  for (const auto& c : categories) {
    if (!c.enabled) continue;
    cat_labels.push_back((c.level == 2 ? "  └ " : "") + c.name);
    cat_ids.push_back(c.id);
  }
  if (search_cat_index_ >= static_cast<int>(cat_labels.size())) {
    search_cat_index_ = 0;
  }

  ImGui::SetNextItemWidth(220.0f);
  ImGui::InputTextWithHint("##kw", "关键词（空格分隔表或）", search_keywords_,
                           sizeof(search_keywords_));
  ImGui::SameLine();
  ImGui::SetNextItemWidth(140.0f);
  if (ImGui::BeginCombo("##cat", cat_labels[search_cat_index_].c_str())) {
    for (int i = 0; i < static_cast<int>(cat_labels.size()); ++i) {
      if (ImGui::Selectable(cat_labels[i].c_str(), search_cat_index_ == i)) {
        search_cat_index_ = i;
        search_page_ = 1;
      }
    }
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(100.0f);
  ImGui::Combo("##cond", &search_condition_idx_, kConditionOptions, 6);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(110.0f);
  ImGui::InputTextWithHint("##loc", "所在地", search_location_,
                           sizeof(search_location_));

  ImGui::SetNextItemWidth(110.0f);
  ImGui::InputFloat("最低价", &search_min_price_, 0.0f, 0.0f, "%.0f");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(110.0f);
  ImGui::InputFloat("最高价(0不限)", &search_max_price_, 0.0f, 0.0f, "%.0f");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(130.0f);
  ImGui::Combo("排序", &search_sort_idx_, kSortOptions, 4);

  GoodsQuery q;
  q.keywords = search_keywords_;
  q.category_id = cat_ids[search_cat_index_];
  q.min_price = search_min_price_ > 0.0f ? search_min_price_ : -1.0;
  q.max_price = search_max_price_ > 0.0f ? search_max_price_ : -1.0;
  if (search_condition_idx_ > 0) {
    q.condition = kConditionOptions[search_condition_idx_];
  }
  q.location = search_location_;
  q.status = GoodsStatus::kPublished;
  q.sort_by = kSortKeys[search_sort_idx_];
  q.page = search_page_;
  q.page_size = 20;

  const SearchPage page = ctx_->search_service()->Search(q);
  ImGui::TextDisabled("共找到 %d 件已发布商品（第 %d 页）", page.total_count,
                      page.page);

  if (ImGui::BeginTable("MarketTable", 6,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("编号", ImGuiTableColumnFlags_WidthFixed, 55.0f);
    ImGui::TableSetupColumn("商品标题", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("价格", ImGuiTableColumnFlags_WidthFixed, 85.0f);
    ImGui::TableSetupColumn("成色", ImGuiTableColumnFlags_WidthFixed, 70.0f);
    ImGui::TableSetupColumn("所在地", ImGuiTableColumnFlags_WidthFixed, 95.0f);
    ImGui::TableSetupColumn("操作", ImGuiTableColumnFlags_WidthFixed, 110.0f);
    ImGui::TableHeadersRow();

    for (const auto& g : page.items) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Text("#%" PRId64, g.id);
      ImGui::TableNextColumn();
      ImGui::Text("%s", g.title.c_str());
      ImGui::TableNextColumn();
      ImGui::TextColored(ImVec4(0.85f, 0.25f, 0.15f, 1.0f), "¥%.2f", g.price);
      ImGui::TableNextColumn();
      ImGui::Text("%s", g.condition.c_str());
      ImGui::TableNextColumn();
      ImGui::Text("%s", g.location.c_str());
      ImGui::TableNextColumn();
      ImGui::PushID(static_cast<int>(g.id));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (ImGui::SmallButton("查看详情 / 预约")) {
        detail_goods_id_ = g.id;
        // Record version snapshot when opening detail page (REQ-015)
        detail_page_version_ = g.version;
        reserve_message_[0] = '\0';
        open_detail_modal_ = true;
      }
      ImGui::PopStyleColor();
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}

void SecondHandGuiApp::RenderGoodsDetailModal() {
  if (open_detail_modal_) {
    ImGui::OpenPopup("商品详情与预约");
    open_detail_modal_ = false;
  }
  ImGui::SetNextWindowSize(ImVec2(560.0f, 440.0f), ImGuiCond_FirstUseEver);
  if (ImGui::BeginPopupModal("商品详情与预约", nullptr,
                             ImGuiWindowFlags_AlwaysAutoResize)) {
    auto g_opt = ctx_->goods_service()->FindById(detail_goods_id_);
    if (!g_opt.has_value()) {
      ImGui::Text("商品不存在");
    } else {
      const Goods& g = *g_opt;
      auto seller = ctx_->user_service()->FindById(g.seller_id);
      ImGui::SetWindowFontScale(1.15f);
      ImGui::Text("%s", g.title.c_str());
      ImGui::SetWindowFontScale(1.0f);
      ui::DrawStatusBadge(ToDisplayString(g.status).c_str(),
                          ui::ColorForGoodsStatus(g.status));
      ImGui::SameLine();
      ImGui::TextColored(ImVec4(0.85f, 0.25f, 0.15f, 1.0f), "¥%.2f", g.price);
      ImGui::SameLine();
      ImGui::TextDisabled("（页面快照版本 v%d / 当前版本 v%d）",
                          detail_page_version_, g.version);

      ImGui::Separator();
      ImGui::TextWrapped("描述：%s", g.description.c_str());
      ImGui::Text("成色：%s   |   所在地：%s", g.condition.c_str(),
                  g.location.c_str());
      ImGui::Text("卖家：%s",
                  seller.has_value() ? seller->DisplayNickname().c_str() : "未知");

      // REQ-001 & REQ-009: Phone number hidden from guests and unreserved buyers
      const User* viewer = current_user_.has_value() ? &(*current_user_) : nullptr;
      if (ctx_->reservation_service()->CanViewSellerPhone(viewer, g.id) &&
          seller.has_value()) {
        ImGui::TextColored(ImVec4(0.055f, 0.486f, 0.400f, 1.0f),
                           "卖家联系电话（预约可见）：%s", seller->phone.c_str());
      } else {
        ImGui::TextDisabled("卖家联系电话：预约成功后可见");
      }

      ImGui::Spacing();
      ImGui::Separator();
      if (current_user_.has_value()) {
        ImGui::InputText("给卖家留言（选填）", reserve_message_,
                         sizeof(reserve_message_));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        if (ImGui::Button("发起预约（线下看货、当面付款）")) {
          auto res = ctx_->reservation_service()->Reserve(
              *current_user_, g.id, GenerateRequestId("GUI"),
              detail_page_version_, reserve_message_);
          ShowToast(res.message, !res.ok);
          if (!res.ok) {
            auto fresh = ctx_->goods_service()->FindById(g.id);
            if (fresh.has_value()) detail_page_version_ = fresh->version;
          } else {
            ImGui::CloseCurrentPopup();
          }
        }
        ImGui::SameLine();
        if (ImGui::Button("举报该商品")) {
          open_report_popup_ = true;
        }
        ImGui::PopStyleColor();
      } else {
        ImGui::TextDisabled("游客模式不可预约或举报，请先登录。");
      }

      if (open_report_popup_) {
        ImGui::Separator();
        ImGui::Combo("举报理由", &report_reason_idx_, kReportReasons, 6);
        ImGui::InputText("补充说明", report_desc_, sizeof(report_desc_));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        if (ImGui::Button("确认提交举报")) {
          auto r = ctx_->audit_service()->SubmitReport(
              *current_user_, "GOODS", g.id, 0,
              kReportReasons[report_reason_idx_], report_desc_);
          ShowToast(r.message, !r.ok);
          if (r.ok) {
            open_report_popup_ = false;
            report_desc_[0] = '\0';
          }
        }
        ImGui::PopStyleColor();
      }
    }

    ImGui::Spacing();
    if (ImGui::Button("关闭")) {
      open_report_popup_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
}

void SecondHandGuiApp::RenderPublishTab() {
  ui::DrawSectionHeader("发布闲置商品", "绑定单个二级分类；提交审核后由管理员上架");
  const auto leaf_cats = ctx_->category_service()->ListEnabledLeafCategories();
  if (leaf_cats.empty()) {
    ImGui::TextColored(ImVec4(0.86f, 0.15f, 0.15f, 1.0f),
                       "暂无可用二级分类，请联系管理员配置。");
    return;
  }
  if (pub_category_idx_ >= static_cast<int>(leaf_cats.size())) {
    pub_category_idx_ = 0;
  }

  ImGui::InputText("商品标题", pub_title_, sizeof(pub_title_));
  ImGui::InputTextMultiline("商品描述", pub_desc_, sizeof(pub_desc_),
                            ImVec2(460.0f, 95.0f));
  if (ImGui::BeginCombo("二级分类", leaf_cats[pub_category_idx_].name.c_str())) {
    for (int i = 0; i < static_cast<int>(leaf_cats.size()); ++i) {
      if (ImGui::Selectable(leaf_cats[i].name.c_str(), pub_category_idx_ == i)) {
        pub_category_idx_ = i;
      }
    }
    ImGui::EndCombo();
  }
  ImGui::InputFloat("售价（元）", &pub_price_, 1.0f, 10.0f, "%.2f");
  ImGui::Combo("成色", &pub_condition_idx_, kConditionOptions + 1, 5);
  ImGui::InputText("交易地点", pub_location_, sizeof(pub_location_));
  ImGui::InputText("图片路径（|分隔）", pub_images_, sizeof(pub_images_));

  ImGui::Spacing();
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
  if (ImGui::Button("保存为草稿", ImVec2(140, 34))) {
    auto res = ctx_->goods_service()->CreateGoods(
        *current_user_, leaf_cats[pub_category_idx_].id, pub_title_, pub_desc_,
        pub_price_, kConditionOptions[pub_condition_idx_ + 1], pub_location_,
        SplitStrings(pub_images_, '|'), false);
    ShowToast(res.message, !res.ok);
    if (res.ok) {
      RefreshCurrentUser();
      pub_title_[0] = '\0';
      pub_desc_[0] = '\0';
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("发布并提交审核", ImVec2(160, 34))) {
    auto res = ctx_->goods_service()->CreateGoods(
        *current_user_, leaf_cats[pub_category_idx_].id, pub_title_, pub_desc_,
        pub_price_, kConditionOptions[pub_condition_idx_ + 1], pub_location_,
        SplitStrings(pub_images_, '|'), true);
    ShowToast(res.message, !res.ok);
    if (res.ok) {
      RefreshCurrentUser();
      pub_title_[0] = '\0';
      pub_desc_[0] = '\0';
    }
  }
  ImGui::PopStyleColor();
}

void SecondHandGuiApp::RenderMyGoodsTab() {
  ui::DrawSectionHeader("我的商品管理", "支持草稿提审、编辑改价、下架、复制再卖与违规申诉");
  const auto items = ctx_->goods_service()->ListBySeller(current_user_->id);
  if (items.empty()) {
    ImGui::TextDisabled("您还没有发布过商品，前往“发布闲置商品”发布第一件吧。");
    return;
  }

  if (ImGui::BeginTable("MyGoodsTable", 6,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 50.0f);
    ImGui::TableSetupColumn("标题", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("价格", ImGuiTableColumnFlags_WidthFixed, 80.0f);
    ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthFixed, 85.0f);
    ImGui::TableSetupColumn("审核/备注", ImGuiTableColumnFlags_WidthFixed, 160.0f);
    ImGui::TableSetupColumn("操作", ImGuiTableColumnFlags_WidthFixed, 230.0f);
    ImGui::TableHeadersRow();

    for (const auto& g : items) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Text("#%" PRId64, g.id);
      ImGui::TableNextColumn();
      ImGui::Text("%s", g.title.c_str());
      ImGui::TableNextColumn();
      ImGui::Text("¥%.2f", g.price);
      ImGui::TableNextColumn();
      ui::DrawStatusBadge(ToDisplayString(g.status).c_str(),
                          ui::ColorForGoodsStatus(g.status));
      ImGui::TableNextColumn();
      ImGui::TextDisabled("%s", g.review_opinion.empty() ? "-" : g.review_opinion.c_str());
      ImGui::TableNextColumn();
      ImGui::PushID(static_cast<int>(g.id));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (g.CanModify()) {
        if (ImGui::SmallButton("编辑/改价")) {
          edit_goods_id_ = g.id;
          edit_original_price_ = g.price;
          std::snprintf(edit_title_, sizeof(edit_title_), "%s", g.title.c_str());
          std::snprintf(edit_desc_, sizeof(edit_desc_), "%s", g.description.c_str());
          edit_price_ = static_cast<float>(g.price);
          std::snprintf(edit_location_, sizeof(edit_location_), "%s", g.location.c_str());
          open_edit_modal_ = true;
        }
        ImGui::SameLine();
      }
      if (g.status == GoodsStatus::kDraft || g.status == GoodsStatus::kTakenDown) {
        if (ImGui::SmallButton("提交审核")) {
          auto r = ctx_->goods_service()->SubmitForReview(*current_user_, g.id);
          ShowToast(r.message, !r.ok);
        }
        ImGui::SameLine();
      }
      if (g.status == GoodsStatus::kPublished) {
        if (ImGui::SmallButton("下架")) {
          auto r = ctx_->goods_service()->TakeDown(*current_user_, g.id, "卖家主动下架");
          ShowToast(r.message, !r.ok);
        }
        ImGui::SameLine();
      }
      if (g.status == GoodsStatus::kCompleted) {
        if (ImGui::SmallButton("复制再卖")) {
          auto r = ctx_->goods_service()->CopyAsNew(*current_user_, g.id);
          ShowToast(r.message, !r.ok);
        }
        ImGui::SameLine();
      }
      if (g.status == GoodsStatus::kViolation) {
        if (ImGui::SmallButton("申诉")) {
          appeal_goods_id_ = g.id;
          appeal_penalty_id_ = 0;
          ImGui::OpenPopup("违规商品申诉");
        }
      }
      ImGui::PopStyleColor();
      if (ImGui::BeginPopup("违规商品申诉")) {
        ImGui::InputText("申诉理由", appeal_reason_, sizeof(appeal_reason_));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        if (ImGui::Button("提交申诉（限1次）")) {
          auto r = ctx_->penalty_service()->SubmitAppeal(
              *current_user_, 0, appeal_goods_id_, appeal_reason_);
          ShowToast(r.message, !r.ok);
          if (r.ok) {
            appeal_reason_[0] = '\0';
            ImGui::CloseCurrentPopup();
          }
        }
        ImGui::PopStyleColor();
        ImGui::EndPopup();
      }
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}

void SecondHandGuiApp::RenderEditGoodsModal() {
  if (open_edit_modal_) {
    ImGui::OpenPopup("编辑商品与改价");
    open_edit_modal_ = false;
  }
  if (ImGui::BeginPopupModal("编辑商品与改价", nullptr,
                             ImGuiWindowFlags_AlwaysAutoResize)) {
    const auto leaf_cats = ctx_->category_service()->ListEnabledLeafCategories();
    if (edit_category_idx_ >= static_cast<int>(leaf_cats.size())) {
      edit_category_idx_ = 0;
    }
    ImGui::TextDisabled("改价前后对比将自动写入操作日志，且已预约期间禁止修改（REQ-030）");
    ImGui::Text("原价：¥%.2f   ->   新价：¥%.2f", edit_original_price_, edit_price_);
    ImGui::Separator();
    ImGui::InputText("标题", edit_title_, sizeof(edit_title_));
    ImGui::InputTextMultiline("描述", edit_desc_, sizeof(edit_desc_),
                              ImVec2(420.0f, 80.0f));
    ImGui::InputFloat("价格", &edit_price_, 1.0f, 10.0f, "%.2f");
    ImGui::InputText("交易地点", edit_location_, sizeof(edit_location_));
    if (!leaf_cats.empty() &&
        ImGui::BeginCombo("分类", leaf_cats[edit_category_idx_].name.c_str())) {
      for (int i = 0; i < static_cast<int>(leaf_cats.size()); ++i) {
        if (ImGui::Selectable(leaf_cats[i].name.c_str(), edit_category_idx_ == i)) {
          edit_category_idx_ = i;
        }
      }
      ImGui::EndCombo();
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
    if (ImGui::Button("保存修改")) {
      int64_t cat_id = leaf_cats.empty() ? 1 : leaf_cats[edit_category_idx_].id;
      auto r = ctx_->goods_service()->ModifyGoods(
          *current_user_, edit_goods_id_, cat_id, edit_title_, edit_desc_,
          edit_price_, kConditionOptions[edit_condition_idx_ + 1],
          edit_location_, {});
      ShowToast(r.message, !r.ok);
      if (r.ok) ImGui::CloseCurrentPopup();
    }
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ImGui::Button("取消")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
}

void SecondHandGuiApp::RenderMyReservationsTab() {
  ui::DrawSectionHeader("我的预约（买家视角）",
                        "预约后可见卖家电话；卖家给货前可取消，给货后请确认收货");
  const auto list = ctx_->reservation_service()->ListByBuyer(current_user_->id);
  if (list.empty()) {
    ImGui::TextDisabled("暂无预约记录。");
    return;
  }
  if (ImGui::BeginTable("BuyerResTable", 7,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("单号", ImGuiTableColumnFlags_WidthFixed, 50.0f);
    ImGui::TableSetupColumn("商品", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("卖家电话", ImGuiTableColumnFlags_WidthFixed, 105.0f);
    ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthFixed, 105.0f);
    ImGui::TableSetupColumn("见面/备注", ImGuiTableColumnFlags_WidthFixed, 160.0f);
    ImGui::TableSetupColumn("成交价", ImGuiTableColumnFlags_WidthFixed, 75.0f);
    ImGui::TableSetupColumn("操作", ImGuiTableColumnFlags_WidthFixed, 160.0f);
    ImGui::TableHeadersRow();

    for (const auto& r : list) {
      auto g = ctx_->goods_service()->FindById(r.goods_id);
      auto seller = ctx_->user_service()->FindById(r.seller_id);
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Text("#%" PRId64, r.id);
      ImGui::TableNextColumn();
      ImGui::Text("%s", g.has_value() ? g->title.c_str() : "商品");
      ImGui::TableNextColumn();
      ImGui::Text("%s", seller.has_value() ? seller->phone.c_str() : "-");
      ImGui::TableNextColumn();
      ui::DrawStatusBadge(ToDisplayString(r.status).c_str(),
                          ui::ColorForReservationStatus(r.status));
      ImGui::TableNextColumn();
      if (!r.reject_reason.empty()) {
        ImGui::TextDisabled("拒绝/终止：%s", r.reject_reason.c_str());
      } else if (!r.meeting_place.empty()) {
        ImGui::Text("%s @ %s", r.meeting_time.c_str(), r.meeting_place.c_str());
      } else {
        ImGui::TextDisabled("%s", r.buyer_message.empty() ? "-" : r.buyer_message.c_str());
      }
      ImGui::TableNextColumn();
      if (r.deal_price > 0.0) {
        ImGui::Text("¥%.2f", r.deal_price);
      } else {
        ImGui::TextDisabled("-");
      }
      ImGui::TableNextColumn();
      ImGui::PushID(static_cast<int>(r.id));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (r.status == ReservationStatus::kWaitSeller) {
        if (ImGui::SmallButton("取消预约")) {
          auto res = ctx_->reservation_service()->CancelByBuyer(*current_user_, r.id);
          ShowToast(res.message, !res.ok);
        }
      } else if (r.status == ReservationStatus::kWaitBuyer) {
        if (ImGui::SmallButton("确认收货")) {
          auto res =
              ctx_->reservation_service()->ConfirmReceiptByBuyer(*current_user_, r.id);
          ShowToast(res.message, !res.ok);
        }
      } else if (r.status == ReservationStatus::kCompleted) {
        if (ImGui::SmallButton("有异议(转举报)")) {
          action_res_id_ = r.id;
          ImGui::OpenPopup("发起交易异议");
        }
      }
      ImGui::PopStyleColor();
      if (ImGui::BeginPopup("发起交易异议")) {
        ImGui::InputText("异议说明", dispute_desc_, sizeof(dispute_desc_));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        if (ImGui::Button("提交异议")) {
          auto d = ctx_->audit_service()->DisputeAutoCompletedReservation(
              *current_user_, action_res_id_, dispute_desc_);
          ShowToast(d.message, !d.ok);
          if (d.ok) {
            dispute_desc_[0] = '\0';
            ImGui::CloseCurrentPopup();
          }
        }
        ImGui::PopStyleColor();
        ImGui::EndPopup();
      }
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}

void SecondHandGuiApp::RenderSellerReservationsTab() {
  ui::DrawSectionHeader("卖家预约管理",
                        "处理买家预约：确认见面并点“已给货”，或填写原因拒绝");
  const auto list = ctx_->reservation_service()->ListBySeller(current_user_->id);
  if (list.empty()) {
    ImGui::TextDisabled("暂无收到的预约请求。");
    return;
  }
  ImGui::SetNextItemWidth(160.0f);
  ImGui::InputText("见面时间", meeting_time_, sizeof(meeting_time_));
  ImGui::SameLine();
  ImGui::SetNextItemWidth(220.0f);
  ImGui::InputText("见面地点", meeting_place_, sizeof(meeting_place_));
  ImGui::SetNextItemWidth(300.0f);
  ImGui::InputText("拒绝原因（拒绝时必填）", reject_reason_, sizeof(reject_reason_));
  ImGui::Spacing();

  if (ImGui::BeginTable("SellerResTable", 6,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("单号", ImGuiTableColumnFlags_WidthFixed, 50.0f);
    ImGui::TableSetupColumn("商品", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("买家与电话", ImGuiTableColumnFlags_WidthFixed, 155.0f);
    ImGui::TableSetupColumn("买家留言", ImGuiTableColumnFlags_WidthFixed, 160.0f);
    ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthFixed, 105.0f);
    ImGui::TableSetupColumn("操作", ImGuiTableColumnFlags_WidthFixed, 175.0f);
    ImGui::TableHeadersRow();

    for (const auto& r : list) {
      auto g = ctx_->goods_service()->FindById(r.goods_id);
      auto buyer = ctx_->user_service()->FindById(r.buyer_id);
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Text("#%" PRId64, r.id);
      ImGui::TableNextColumn();
      ImGui::Text("%s", g.has_value() ? g->title.c_str() : "商品");
      ImGui::TableNextColumn();
      if (buyer.has_value()) {
        ImGui::Text("%s (%s)", buyer->DisplayNickname().c_str(),
                    buyer->phone.c_str());
      }
      ImGui::TableNextColumn();
      ImGui::TextDisabled("%s", r.buyer_message.empty() ? "-" : r.buyer_message.c_str());
      ImGui::TableNextColumn();
      ui::DrawStatusBadge(ToDisplayString(r.status).c_str(),
                          ui::ColorForReservationStatus(r.status));
      ImGui::TableNextColumn();
      ImGui::PushID(static_cast<int>(r.id));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (r.status == ReservationStatus::kWaitSeller) {
        if (ImGui::SmallButton("确认已给货")) {
          auto res = ctx_->reservation_service()->ConfirmDeliveredBySeller(
              *current_user_, r.id, meeting_time_, meeting_place_);
          ShowToast(res.message, !res.ok);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("拒绝预约")) {
          auto res = ctx_->reservation_service()->RejectBySeller(
              *current_user_, r.id, reject_reason_);
          ShowToast(res.message, !res.ok);
        }
      } else {
        ImGui::TextDisabled("无需操作");
      }
      ImGui::PopStyleColor();
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}

void SecondHandGuiApp::RenderMessagesTab() {
  ui::DrawSectionHeader("站内消息中心", "预约、审核、违规、超时提醒（保留一年）");
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
  if (ImGui::Button("全部标为已读")) {
    ctx_->notification_service()->MarkAllRead(current_user_->id);
    ShowToast("全部消息已标记为已读", false);
  }
  ImGui::PopStyleColor();
  ImGui::Spacing();

  const auto messages = ctx_->notification_service()->ListForUser(current_user_->id);
  for (const auto& m : messages) {
    ImGui::PushID(static_cast<int>(m.id));
    ImGui::BeginChild("MsgCard", ImVec2(0, 62), ImGuiChildFlags_Borders);
    if (!m.is_read) {
      ui::DrawStatusBadge("未读", ImVec4(0.86f, 0.15f, 0.15f, 1.0f));
      ImGui::SameLine();
    }
    ImGui::TextColored(ImVec4(0.055f, 0.486f, 0.400f, 1.0f), "[%s]", m.type.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("%s", FormatTimestamp(m.created_at).c_str());
    if (!m.is_read) {
      ImGui::SameLine();
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (ImGui::SmallButton("已读")) {
        ctx_->notification_service()->MarkRead(m.id, current_user_->id);
      }
      ImGui::PopStyleColor();
    }
    ImGui::TextWrapped("%s", m.content.c_str());
    ImGui::EndChild();
    ImGui::PopID();
  }
}

void SecondHandGuiApp::RenderAccountTab() {
  ui::DrawSectionHeader("我的账号、举报记录与个人日志",
                        "REQ-021 软注销、REQ-022 我的举报、REQ-023 可见日志");
  ImGui::Text("昵称：%s  |  手机号：%s  |  违规次数：%d",
              current_user_->DisplayNickname().c_str(),
              current_user_->phone.c_str(), current_user_->violation_count);
  ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.80f, 0.20f, 0.20f, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
  if (ImGui::SmallButton("注销当前账号（脱敏保留历史）")) {
    auto r = ctx_->user_service()->Deregister(*current_user_);
    ShowToast(r.message, !r.ok);
    if (r.ok) {
      current_user_.reset();
      guest_mode_ = false;
      ImGui::PopStyleColor(2);
      return;
    }
  }
  ImGui::PopStyleColor(2);

  ImGui::Spacing();
  if (ImGui::BeginTabBar("AccountSubTabs")) {
    if (ImGui::BeginTabItem("我的举报")) {
      const auto reps = ctx_->audit_service()->ListReportsByReporter(current_user_->id);
      if (ImGui::BeginTable("MyRepTable", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 45);
        ImGui::TableSetupColumn("对象", ImGuiTableColumnFlags_WidthFixed, 100);
        ImGui::TableSetupColumn("理由", ImGuiTableColumnFlags_WidthFixed, 90);
        ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthFixed, 95);
        ImGui::TableSetupColumn("处理结果", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (const auto& rep : reps) {
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::Text("#%" PRId64, rep.id);
          ImGui::TableNextColumn();
          ImGui::Text("%s#%" PRId64, rep.target_type.c_str(),
                      rep.target_id);
          ImGui::TableNextColumn();
          ImGui::Text("%s", rep.reason.c_str());
          ImGui::TableNextColumn();
          ui::DrawStatusBadge(ToDisplayString(rep.status).c_str(),
                              ui::ColorForReportStatus(rep.status));
          ImGui::TableNextColumn();
          ImGui::Text("%s", rep.result.empty() ? "待管理员处理" : rep.result.c_str());
        }
        ImGui::EndTable();
      }
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("我可见的操作日志")) {
      const auto logs = ctx_->log_service()->QueryVisibleLogs(*current_user_, 100);
      if (ImGui::BeginTable("MyLogTable", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("时间", ImGuiTableColumnFlags_WidthFixed, 145);
        ImGui::TableSetupColumn("动作", ImGuiTableColumnFlags_WidthFixed, 120);
        ImGui::TableSetupColumn("对象", ImGuiTableColumnFlags_WidthFixed, 100);
        ImGui::TableSetupColumn("状态变更", ImGuiTableColumnFlags_WidthFixed, 160);
        ImGui::TableSetupColumn("原因说明", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (const auto& l : logs) {
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::Text("%s", FormatTimestamp(l.created_at).c_str());
          ImGui::TableNextColumn();
          ImGui::Text("%s", l.action.c_str());
          ImGui::TableNextColumn();
          ImGui::Text("%s#%" PRId64, l.target_type.c_str(),
                      l.target_id);
          ImGui::TableNextColumn();
          ImGui::Text("%s -> %s", l.before_state.c_str(), l.after_state.c_str());
          ImGui::TableNextColumn();
          ImGui::Text("%s", l.reason.c_str());
        }
        ImGui::EndTable();
      }
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
}

}  // namespace secondhand
