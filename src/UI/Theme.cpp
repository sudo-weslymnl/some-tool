#include "UI/Theme.h"
#include "imgui.h"

namespace {
    void ApplySharedMetrics() {
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = 8.0f;
        style.ChildRounding = 6.0f;
        style.FrameRounding = 5.0f;
        style.PopupRounding = 6.0f;
        style.ScrollbarRounding = 9.0f;
        style.GrabRounding = 5.0f;
        style.WindowPadding = ImVec2(12, 12);
        style.FramePadding = ImVec2(8, 6);
        style.ItemSpacing = ImVec2(8, 8);
    }
}

namespace Theme {
    void ApplyModernDarkStyle() {
        ImGui::StyleColorsDark();
        ApplySharedMetrics();

        ImVec4* colors = ImGui::GetStyle().Colors;
        colors[ImGuiCol_WindowBg]       = ImVec4(0.09f, 0.09f, 0.11f, 1.00f);
        colors[ImGuiCol_ChildBg]        = ImVec4(0.12f, 0.12f, 0.15f, 1.00f);
        colors[ImGuiCol_PopupBg]        = ImVec4(0.12f, 0.12f, 0.15f, 0.95f);
        colors[ImGuiCol_Border]         = ImVec4(0.22f, 0.22f, 0.27f, 0.80f);
        colors[ImGuiCol_FrameBg]        = ImVec4(0.16f, 0.16f, 0.20f, 1.00f);
        colors[ImGuiCol_FrameBgHovered] = ImVec4(0.22f, 0.22f, 0.28f, 1.00f);
        colors[ImGuiCol_FrameBgActive]  = ImVec4(0.28f, 0.28f, 0.36f, 1.00f);
        colors[ImGuiCol_TitleBg]        = ImVec4(0.09f, 0.09f, 0.11f, 1.00f);
        colors[ImGuiCol_TitleBgActive]  = ImVec4(0.12f, 0.12f, 0.15f, 1.00f);
        colors[ImGuiCol_Button]         = ImVec4(0.25f, 0.45f, 0.90f, 1.00f);
        colors[ImGuiCol_ButtonHovered]  = ImVec4(0.30f, 0.52f, 1.00f, 1.00f);
        colors[ImGuiCol_ButtonActive]   = ImVec4(0.20f, 0.38f, 0.78f, 1.00f);
        colors[ImGuiCol_Header]         = ImVec4(0.20f, 0.20f, 0.26f, 1.00f);
        colors[ImGuiCol_HeaderHovered]  = ImVec4(0.25f, 0.25f, 0.32f, 1.00f);
        colors[ImGuiCol_HeaderActive]   = ImVec4(0.30f, 0.30f, 0.38f, 1.00f);
    }

    void ApplyModernLightStyle() {
        ImGui::StyleColorsLight();
        ApplySharedMetrics();

        ImVec4* colors = ImGui::GetStyle().Colors;
        colors[ImGuiCol_WindowBg]       = ImVec4(0.95f, 0.96f, 0.98f, 1.00f);
        colors[ImGuiCol_ChildBg]        = ImVec4(0.99f, 0.99f, 1.00f, 1.00f);
        colors[ImGuiCol_PopupBg]        = ImVec4(0.99f, 0.99f, 1.00f, 0.98f);
        colors[ImGuiCol_Border]         = ImVec4(0.75f, 0.78f, 0.83f, 0.75f);
        colors[ImGuiCol_FrameBg]        = ImVec4(0.90f, 0.92f, 0.95f, 1.00f);
        colors[ImGuiCol_FrameBgHovered] = ImVec4(0.84f, 0.89f, 0.97f, 1.00f);
        colors[ImGuiCol_FrameBgActive]  = ImVec4(0.78f, 0.85f, 0.96f, 1.00f);
        colors[ImGuiCol_Button]         = ImVec4(0.20f, 0.42f, 0.82f, 1.00f);
        colors[ImGuiCol_ButtonHovered]  = ImVec4(0.26f, 0.49f, 0.91f, 1.00f);
        colors[ImGuiCol_ButtonActive]   = ImVec4(0.16f, 0.35f, 0.72f, 1.00f);
        colors[ImGuiCol_Header]         = ImVec4(0.82f, 0.87f, 0.95f, 1.00f);
        colors[ImGuiCol_HeaderHovered]  = ImVec4(0.75f, 0.83f, 0.95f, 1.00f);
        colors[ImGuiCol_HeaderActive]   = ImVec4(0.68f, 0.78f, 0.94f, 1.00f);
    }
}
