// Copyright 2026 SE-Lab Second-Hand Trading System
#include <cstdio>

#include "secondhand/gui/app_gui.h"

namespace secondhand {

void SecondHandGuiApp::RenderAuthScreen() {
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const float card_w = 480.0f;
  const float card_h = 470.0f;
  const float start_x = (avail.x - card_w) * 0.5f;
  const float start_y = (avail.y - card_h) * 0.35f;
  if (start_x > 0.0f) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + start_x);
  if (start_y > 0.0f) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + start_y);

  ImGui::BeginChild("AuthCard", ImVec2(card_w, card_h), ImGuiChildFlags_Borders);
  ImGui::SetWindowFontScale(1.3f);
  ImGui::TextColored(ImVec4(0.055f, 0.486f, 0.400f, 1.0f),
                     "拾物集 · 校园二手交易系统");
  ImGui::SetWindowFontScale(1.0f);
  ImGui::TextDisabled("仅支持手机号+密码登录，预约不涉及在线支付与实名认证");
  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  if (ImGui::BeginTabBar("AuthTabs")) {
    if (ImGui::BeginTabItem("账号登录")) {
      auth_mode_ = 0;
      ImGui::Spacing();
      ImGui::InputText("手机号", login_phone_, sizeof(login_phone_));
      ImGui::InputText("密码", login_password_, sizeof(login_password_),
                       ImGuiInputTextFlags_Password);
      ImGui::Spacing();
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (ImGui::Button("立即登录", ImVec2(-1, 36))) {
        auto res = ctx_->auth_service()->Login(login_phone_, login_password_);
        if (res.ok && res.data.has_value()) {
          current_user_ = *res.data;
          guest_mode_ = false;
          ShowToast("欢迎回来，" + current_user_->DisplayNickname(), false);
        } else {
          ShowToast(res.message, true);
        }
      }
      ImGui::PopStyleColor();

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::TextDisabled("快捷演示账号（点击自动填充）：");
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (ImGui::SmallButton("买家/卖家 林小满")) {
        std::snprintf(login_phone_, sizeof(login_phone_), "13800138001");
        std::snprintf(login_password_, sizeof(login_password_), "123456");
      }
      ImGui::SameLine();
      if (ImGui::SmallButton("买家/卖家 陈同学")) {
        std::snprintf(login_phone_, sizeof(login_phone_), "13800138002");
        std::snprintf(login_password_, sizeof(login_password_), "123456");
      }
      ImGui::SameLine();
      if (ImGui::SmallButton("管理员后台")) {
        std::snprintf(login_phone_, sizeof(login_phone_), "13800138000");
        std::snprintf(login_password_, sizeof(login_password_), "admin123");
      }
      ImGui::PopStyleColor();

      ImGui::Spacing();
      if (ImGui::Selectable("以游客身份浏览已发布商品（不可预约、不可见卖家电话）")) {
        guest_mode_ = true;
        current_user_.reset();
        buyer_tab_ = BuyerTab::kMarket;
      }
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("新用户注册")) {
      auth_mode_ = 1;
      ImGui::Spacing();
      ImGui::InputText("手机号（11位）", reg_phone_, sizeof(reg_phone_));
      ImGui::InputText("昵称（不可重复）", reg_nickname_, sizeof(reg_nickname_));
      ImGui::InputText("登录密码（>=6位）", reg_password_, sizeof(reg_password_),
                       ImGuiInputTextFlags_Password);
      ImGui::TextDisabled("注册完成默认为买家，发布商品后自动拥有卖家能力。");
      ImGui::Spacing();
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (ImGui::Button("注册并登录", ImVec2(-1, 36))) {
        auto res = ctx_->auth_service()->Register(reg_phone_, reg_nickname_,
                                                  reg_password_);
        if (res.ok && res.data.has_value()) {
          current_user_ = *res.data;
          guest_mode_ = false;
          ShowToast(res.message, false);
        } else {
          ShowToast(res.message, true);
        }
      }
      ImGui::PopStyleColor();
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("找回密码")) {
      auth_mode_ = 2;
      ImGui::Spacing();
      ImGui::InputText("已注册手机号", reset_phone_, sizeof(reset_phone_));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (ImGui::Button("1. 获取模拟短信验证码")) {
        auto res = ctx_->auth_service()->RequestPasswordResetCode(reset_phone_);
        if (res.ok && res.data.has_value()) {
          latest_mock_sms_ = *res.data;
          ShowToast(res.message, false);
        } else {
          ShowToast(res.message, true);
        }
      }
      ImGui::PopStyleColor();
      if (!latest_mock_sms_.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.055f, 0.486f, 0.400f, 1.0f),
                           "模拟短信验证码：%s", latest_mock_sms_.c_str());
      }
      ImGui::InputText("2. 短信验证码", reset_code_, sizeof(reset_code_));
      ImGui::InputText("3. 设置新密码", reset_new_password_,
                       sizeof(reset_new_password_),
                       ImGuiInputTextFlags_Password);
      ImGui::Spacing();
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
      if (ImGui::Button("提交重置密码", ImVec2(-1, 36))) {
        auto res = ctx_->auth_service()->ResetPassword(reset_phone_, reset_code_,
                                                       reset_new_password_);
        ShowToast(res.message, !res.ok);
        if (res.ok) {
          latest_mock_sms_.clear();
        }
      }
      ImGui::PopStyleColor();
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  ImGui::EndChild();
}

}  // namespace secondhand
