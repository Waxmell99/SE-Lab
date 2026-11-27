// Copyright 2026 SE-Lab Second-Hand Trading System
#include "secondhand/gui/app_gui.h"

namespace secondhand {
namespace ui {

void ApplyBrandTheme() {
  ImGui::StyleColorsLight();
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowRounding = 8.0f;
  style.ChildRounding = 10.0f;
  style.FrameRounding = 6.0f;
  style.PopupRounding = 8.0f;
  style.TabRounding = 6.0f;
  style.WindowPadding = ImVec2(14.0f, 12.0f);
  style.FramePadding = ImVec2(10.0f, 6.0f);
  style.ItemSpacing = ImVec2(10.0f, 8.0f);
  style.ChildBorderSize = 1.0f;
  style.FrameBorderSize = 1.0f;

  ImVec4* c = style.Colors;
  // Lab 2 visual palette: #F4F6F8 canvas, #FFFFFF card, #0E7C66 brand green
  c[ImGuiCol_WindowBg] = ImVec4(0.957f, 0.965f, 0.973f, 1.0f);
  c[ImGuiCol_ChildBg] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
  c[ImGuiCol_PopupBg] = ImVec4(1.0f, 1.0f, 1.0f, 0.98f);
  c[ImGuiCol_Text] = ImVec4(0.067f, 0.094f, 0.153f, 1.0f);
  c[ImGuiCol_TextDisabled] = ImVec4(0.420f, 0.447f, 0.502f, 1.0f);
  c[ImGuiCol_Border] = ImVec4(0.870f, 0.890f, 0.915f, 1.0f);
  c[ImGuiCol_FrameBg] = ImVec4(0.980f, 0.984f, 0.990f, 1.0f);
  c[ImGuiCol_FrameBgHovered] = ImVec4(0.930f, 0.965f, 0.955f, 1.0f);
  c[ImGuiCol_FrameBgActive] = ImVec4(0.880f, 0.945f, 0.930f, 1.0f);

  c[ImGuiCol_Button] = ImVec4(0.055f, 0.486f, 0.400f, 1.0f);
  c[ImGuiCol_ButtonHovered] = ImVec4(0.071f, 0.659f, 0.541f, 1.0f);
  c[ImGuiCol_ButtonActive] = ImVec4(0.043f, 0.392f, 0.322f, 1.0f);
  c[ImGuiCol_Header] = ImVec4(0.055f, 0.486f, 0.400f, 0.16f);
  c[ImGuiCol_HeaderHovered] = ImVec4(0.071f, 0.659f, 0.541f, 0.28f);
  c[ImGuiCol_HeaderActive] = ImVec4(0.055f, 0.486f, 0.400f, 0.38f);
  c[ImGuiCol_Tab] = ImVec4(0.910f, 0.930f, 0.940f, 1.0f);
  c[ImGuiCol_TabHovered] = ImVec4(0.071f, 0.659f, 0.541f, 0.80f);
  c[ImGuiCol_TabSelected] = ImVec4(0.055f, 0.486f, 0.400f, 1.0f);
  c[ImGuiCol_TableHeaderBg] = ImVec4(0.935f, 0.955f, 0.950f, 1.0f);
  c[ImGuiCol_TableRowBgAlt] = ImVec4(0.980f, 0.985f, 0.990f, 1.0f);
}

ImVec4 ColorForGoodsStatus(GoodsStatus status) {
  switch (status) {
    case GoodsStatus::kPublished:
      return ImVec4(0.055f, 0.540f, 0.400f, 1.0f);  // Green
    case GoodsStatus::kReserved:
      return ImVec4(0.145f, 0.388f, 0.922f, 1.0f);  // Blue
    case GoodsStatus::kCompleted:
      return ImVec4(0.486f, 0.227f, 0.929f, 1.0f);  // Purple
    case GoodsStatus::kPendingReview:
      return ImVec4(0.900f, 0.540f, 0.040f, 1.0f);  // Amber
    case GoodsStatus::kViolation:
      return ImVec4(0.863f, 0.149f, 0.149f, 1.0f);  // Red
    case GoodsStatus::kDraft:
    case GoodsStatus::kTakenDown:
      return ImVec4(0.420f, 0.447f, 0.502f, 1.0f);  // Gray
  }
  return ImVec4(0.42f, 0.45f, 0.50f, 1.0f);
}

ImVec4 ColorForReservationStatus(ReservationStatus status) {
  switch (status) {
    case ReservationStatus::kWaitSeller:
      return ImVec4(0.900f, 0.540f, 0.040f, 1.0f);
    case ReservationStatus::kWaitBuyer:
      return ImVec4(0.145f, 0.388f, 0.922f, 1.0f);
    case ReservationStatus::kCompleted:
      return ImVec4(0.055f, 0.540f, 0.400f, 1.0f);
    case ReservationStatus::kTerminatedViolation:
      return ImVec4(0.863f, 0.149f, 0.149f, 1.0f);
    case ReservationStatus::kCancelled:
    case ReservationStatus::kRejected:
    case ReservationStatus::kAutoCancelled:
      return ImVec4(0.420f, 0.447f, 0.502f, 1.0f);
  }
  return ImVec4(0.42f, 0.45f, 0.50f, 1.0f);
}

ImVec4 ColorForReportStatus(ReportStatus status) {
  switch (status) {
    case ReportStatus::kPending:
      return ImVec4(0.900f, 0.540f, 0.040f, 1.0f);
    case ReportStatus::kViolated:
      return ImVec4(0.863f, 0.149f, 0.149f, 1.0f);
    case ReportStatus::kWarned:
      return ImVec4(0.750f, 0.380f, 0.050f, 1.0f);
    case ReportStatus::kClosed:
      return ImVec4(0.420f, 0.447f, 0.502f, 1.0f);
  }
  return ImVec4(0.42f, 0.45f, 0.50f, 1.0f);
}

void DrawStatusBadge(const char* label, const ImVec4& color) {
  ImGui::PushStyleColor(ImGuiCol_Button, color);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, color);
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
  ImGui::SmallButton(label);
  ImGui::PopStyleColor(4);
}

void DrawSectionHeader(const char* title, const char* subtitle) {
  ImGui::TextColored(ImVec4(0.055f, 0.486f, 0.400f, 1.0f), "%s", title);
  if (subtitle != nullptr && subtitle[0] != '\0') {
    ImGui::SameLine();
    ImGui::TextDisabled("  |  %s", subtitle);
  }
  ImGui::Separator();
}

void DrawMetricCard(const char* label,
                    const char* value,
                    const ImVec4& accent_color) {
  ImGui::BeginChild(label, ImVec2(190.0f, 78.0f), ImGuiChildFlags_Borders);
  ImGui::TextDisabled("%s", label);
  ImGui::Spacing();
  ImGui::SetWindowFontScale(1.35f);
  ImGui::TextColored(accent_color, "%s", value);
  ImGui::SetWindowFontScale(1.0f);
  ImGui::EndChild();
}

}  // namespace ui
}  // namespace secondhand
