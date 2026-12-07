// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/gui/app_gui.h"

#include <string>

namespace secondhand {

SecondHandGuiApp::SecondHandGuiApp(AppContext* ctx) : ctx_(ctx) {}

void SecondHandGuiApp::ShowToast(const std::string& msg, bool is_error) {
  toast_message_ = msg;
  toast_is_error_ = is_error;
  toast_frames_left_ = 300;
}

void SecondHandGuiApp::RefreshCurrentUser() {
  if (!current_user_.has_value()) return;
  auto fresh = ctx_->user_service()->FindById(current_user_->id);
  if (fresh.has_value()) {
    current_user_ = *fresh;
  }
}

void SecondHandGuiApp::RenderFrame() {
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->WorkPos);
  ImGui::SetNextWindowSize(viewport->WorkSize);
  const ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoBringToFrontOnFocus;

  ImGui::Begin("SecondHandMainViewport", nullptr, flags);

  if (toast_frames_left_ > 0 && !toast_message_.empty()) {
    --toast_frames_left_;
    const ImVec4 banner_color =
        toast_is_error_ ? ImVec4(0.863f, 0.149f, 0.149f, 1.0f)
                        : ImVec4(0.055f, 0.486f, 0.400f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, banner_color);
    ImGui::BeginChild("ToastBanner", ImVec2(0, 34), ImGuiChildFlags_Borders);
    ImGui::TextColored(ImVec4(1, 1, 1, 1), "%s  %s",
                       toast_is_error_ ? "[提示/拦截]" : "[成功]",
                       toast_message_.c_str());
    ImGui::EndChild();
    ImGui::PopStyleColor();
  }

  if (!current_user_.has_value() && !guest_mode_) {
    RenderAuthScreen();
  } else if (current_user_.has_value() &&
             current_user_->role == UserRole::kAdmin) {
    RenderAdminShell();
  } else {
    RenderBuyerSellerShell();
  }

  ImGui::End();
}

}  // namespace secondhand
