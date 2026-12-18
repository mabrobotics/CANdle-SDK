#include "GuiStyle.hpp"
#include "imgui.h"

/*

Style

*/

void GuiStyle::comboStyle(const char* text, float framePaddingY)
{
    ImGui::PushStyleColor(ImGuiCol_Button, buttonColor);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, buttonColor);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, mabColorHovered);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mabColor);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, mabColor);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, mabColorHovered);
    ImGui::PushStyleColor(ImGuiCol_Header, mabColorHovered);

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, framePaddingY));

    if (text)
    {
        ImGui::SetCursorPosX(leftMenuPadding);
        ImGui::Text("%s", text);
    }
}

void GuiStyle::buttonStyle()
{
    ImGui::PushStyleColor(ImGuiCol_Button, buttonColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mabColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, buttonColor);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
}

void GuiStyle::buttonSelectStyle(bool flag)
{
    ImVec4 colorNormal, colorHovered, colorActive;

    if (flag)
    {
        colorNormal  = buttonColor;
        colorHovered = mabColorHovered;
        colorActive  = buttonColor;
    }
    else
    {
        colorNormal  = clear_color;
        colorHovered = mabColorHovered;
        colorActive  = mabColor;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);

    ImGui::PushStyleColor(ImGuiCol_Button, colorNormal);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colorHovered);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, colorActive);
}

void GuiStyle::buttonImportantStyle(bool& flag)
{
    ImVec4 colorNormal, colorHovered, colorActive;
    float  borderSize;

    if (flag)
    {
        borderSize   = 0.0f;
        colorNormal  = mabColor;
        colorHovered = mabColorHovered;
        colorActive  = mabColor;
    }
    else
    {
        borderSize   = 1.0f;
        colorNormal  = buttonColor;
        colorHovered = mabColorHovered;
        colorActive  = mabColor;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, borderSize);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);

    ImGui::PushStyleColor(ImGuiCol_Border, mabColor);
    ImGui::PushStyleColor(ImGuiCol_Button, colorNormal);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colorHovered);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, colorActive);
}

void GuiStyle::buttonInvisibleStyle()
{
    ImGui::PushStyleColor(ImGuiCol_Button, transparent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mabColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, buttonColor);

    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
}

void GuiStyle::buttonMotionStyle()
{
    ImGui::PushStyleColor(ImGuiCol_Button, buttonMotionColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mabColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, buttonColor);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
}

void GuiStyle::buttonControlStyle()
{
    ImGui::PushStyleColor(ImGuiCol_Button, buttonControlColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mabColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, buttonColor);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
}

void GuiStyle::buttonSetterStyle()
{
    ImGui::PushStyleColor(ImGuiCol_Button, buttonSetterColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mabColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, buttonColor);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
}

void GuiStyle::buttonCloseStyle()
{
    ImGui::PushStyleColor(ImGuiCol_Button, redColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mabColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, buttonColor);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
}

void GuiStyle::buttonEstopStyle(bool& flag)
{
    ImGui::PushStyleColor(ImGuiCol_Button, flag ? redColorPressed : redColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, flag ? redColorPressed : mabColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, buttonColor);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, flag ? 2.0f : 0.0f);
}

void GuiStyle::checkboxStyle()
{
    ImGui::PushStyleColor(ImGuiCol_CheckMark, mabColor);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, buttonColor);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, mabColorHovered);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameCheckbox);
}

void GuiStyle::popupStyle()
{
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, GuiStyle::mabColor);
}

void GuiStyle::tableStyle()
{
    ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, GuiStyle::buttonColorDimmed);
    ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, GuiStyle::buttonColor);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, mabColorHovered);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, mabColor);

    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(8.0f, 6.0f));
}

void GuiStyle::childInnerStyle()
{
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, GuiStyle::roundingFrameButton);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        ImVec2(GuiStyle::insideWindowPadding_y, GuiStyle::insideWindowPadding_y));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                        ImVec2(GuiStyle::insideWindowPadding_y, GuiStyle::insideWindowPadding_y));
}

void GuiStyle::childOuterStyle()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        ImVec2(GuiStyle::leftMenuPadding, GuiStyle::windowsPadding));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                        ImVec2(GuiStyle::insideWindowPadding_x, GuiStyle::insideWindowPadding_y));
}

void GuiStyle::scriptSpaceStyle(ImVec2 minimum, ImVec2 maximum)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    const float gridHeight = 20.0f;

    drawList->AddRectFilled(minimum, maximum, bgColor);
    for (float x = minimum.x; x < maximum.x; x += gridHeight)
        drawList->AddLine(ImVec2(x, minimum.y), ImVec2(x, maximum.y), lineColor);
    for (float y = minimum.y; y < maximum.y; y += gridHeight)
        drawList->AddLine(ImVec2(minimum.x, y), ImVec2(maximum.x, y), lineColor);
    drawList->AddRect(minimum, maximum, borderColor);
}

/*

End style functions

*/

void GuiStyle::endComboStyle()
{
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(7);
}

void GuiStyle::endButtonStyle()
{
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
}

void GuiStyle::endButtonSelectStyle()
{
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
}

void GuiStyle::endButtonImportantStyle()
{
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
}

void GuiStyle::endButtonInvisibleStyle()
{
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(3);
}

void GuiStyle::endButtonEstopStyle()
{
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(3);
}

void GuiStyle::endCheckboxStyle()
{
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar();
}

void GuiStyle::endPopupStyle()
{
    ImGui::PopStyleColor();
}

void GuiStyle::endTableStyle()
{
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar();
}

void GuiStyle::endChildInnerStyle()
{
    ImGui::PopStyleVar(3);
}

void GuiStyle::endChildOuterStyle()
{
    ImGui::PopStyleVar(2);
}

/*

Helper functions

*/

void GuiStyle::centerText(const char* text)
{
    float windowWidth = ImGui::GetWindowSize().x;
    float textWidth   = ImGui::CalcTextSize(text).x;

    ImGui::SetCursorPosX((windowWidth - textWidth) * 0.5f);
    ImGui::TextUnformatted(text);
}

bool GuiStyle::drawBigInputFloat(const char* label,
                                 float*      v,
                                 float       step,
                                 float       step_fast,
                                 const char* format,
                                 float       windowWidth,
                                 const char* unit)
{
    bool valueChanged = false;

    std::string formatStr = format;
    if (unit != nullptr && unit[0] != '\0')
    {
        formatStr += " ";
        formatStr += unit;
    }

    ImGui::PushStyleColor(ImGuiCol_Button, buttonColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mabColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, mabColor);

    ImGui::PushStyleColor(ImGuiCol_FrameBg, buttonColor);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, mabColor);
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, mabColor);

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2(roundingFrameButton, roundingFrameButton));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, roundingFrameButton);

    ImGui::PushID(label);
    float frameHeight = ImGui::GetFrameHeight();
    float buttonSize  = frameHeight;
    float spacing     = ImGui::GetStyle().ItemInnerSpacing.x;

    float interactableWidth = ImGui::CalcItemWidth();
    float inputWidth        = interactableWidth - (buttonSize + spacing) * 2.0f;

    float labelWidth = 0.0f;

    float totalWidgetWidth = interactableWidth + labelWidth;

    if (windowWidth > totalWidgetWidth)
    {
        float offsetX = (windowWidth - totalWidgetWidth) / 2.0f;
        ImGui::SetCursorPosX(offsetX);
    }

    ImGui::PushButtonRepeat(true);

    if (ImGui::Button("-", ImVec2(buttonSize, 0)))
    {
        *v -= ImGui::GetIO().KeyCtrl ? step_fast : step;
        valueChanged = true;
    }
    ImGui::SameLine(0, spacing);

    ImGui::SetNextItemWidth(inputWidth);
    if (ImGui::InputFloat("##input", v, 0.0f, 0.0f, formatStr.c_str(), ImGuiInputTextFlags_None))
    {
        valueChanged = true;
    }
    ImGui::SameLine(0, spacing);

    if (ImGui::Button("+", ImVec2(buttonSize, 0)))
    {
        *v += ImGui::GetIO().KeyCtrl ? step_fast : step;
        valueChanged = true;
    }

    ImGui::PopButtonRepeat();

    ImGui::PopID();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(6);

    return valueChanged;
}

bool GuiStyle::buttonColorInputFloat(
    const char* label, float* v, float step, float step_fast, const char* format)
{
    ImVec4 bgColor = ImVec4(0.167f, 0.165f, 0.196f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, bgColor);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, bgColor);
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, bgColor);
    bool valueChanged = ImGui::InputFloat(label, v, step, step_fast, format);
    ImGui::PopStyleColor(3);
    return valueChanged;
}