#include "Diagnostics.hpp"
#include <memory>
#include "GuiStyle.hpp"
#include "commonMemory.hpp"
#include "imgui.h"
#include "mab_types.hpp"

Diagnostics::Diagnostics(std::shared_ptr<commonMemory_S> commonMemory, ImGuiIO& io)
    : m_data(commonMemory), m_io(io)
{
}

void Diagnostics::drawDiagnosticsMenu()
{
    drawMDConfigurationMenu();

    ImGui::SameLine();
    diagnosticsWindowWidth =
        (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    drawInfoMenu();

    ImGui::SameLine();
    drawErrorInfoMenu();
}

/*

Diagnostics Draw Functions

*/

void Diagnostics::drawMDConfigurationMenu()
{
    GuiStyle::childOuterStyle();
    if (ImGui::BeginChild("MD Configuration Menu",
                          ImVec2(GuiStyle::leftMenuBarWidth, -1),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                          GuiStyle::flagsBackMenu))
    {
        bool testOngoing = m_data->testOngoing;

        if (testOngoing)
            ImGui::BeginDisabled();

        ImGui::PushFont(nullptr, GuiStyle::headerFontSize);
        ImGui::Text("MD Configuration");
        ImGui::PopFont();

        drawSelectMDButton();

        if (testOngoing)
            ImGui::EndDisabled();
    }
    ImGui::EndChild();
    GuiStyle::endChildOuterStyle();
}

void Diagnostics::drawInfoMenu()
{
    GuiStyle::childOuterStyle();
    if (ImGui::BeginChild("MD Diagnostics Menu",
                          ImVec2(diagnosticsWindowWidth, -1),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                          GuiStyle::flagsBackMenu))
    {
        bool          testOngoing          = m_data->testOngoing;
        mab::canId_t  currentlyDiagnosedID = m_data->selectedMDForDiagnostics;
        Diagnostics_S diagnostic;
        {
            std::lock_guard<std::mutex> lock(m_data->mtx);
            diagnostic = m_data->diagnostics_S;
        }

        if (testOngoing)
            ImGui::BeginDisabled();

        ImGui::PushFont(nullptr, GuiStyle::headerFontSize);
        ImGui::Text("Diagnostics");
        ImGui::PopFont();

        if (currentlyDiagnosedID == 0)
        {
            ImGui::TextDisabled("Select an MD to see diagnostics.");
        }
        else
        {
            ImGui::Text("Firmware version: ");
            ImGui::SameLine();
            ImGui::Text("v%d.%d.%d.%c_%s_%s",
                        diagnostic.fwVersion.s.major,
                        diagnostic.fwVersion.s.minor,
                        diagnostic.fwVersion.s.revision,
                        diagnostic.fwVersion.s.tag,
                        diagnostic.commitHash.c_str(),
                        diagnostic.buildDate.c_str());

            ImGui::SeparatorText("Driver");
            if (diagnostic.legacyDriver)
            {
                ImGui::Text("Type (legacy): %s", diagnostic.driverType.c_str());
            }
            else
            {
                ImGui::Text("Type: %s", diagnostic.driverType.c_str());
                ImGui::Text("Batch: %s", diagnostic.batch.c_str());
                ImGui::Text("Manufactured: %s", diagnostic.manufactured.c_str());
            }
            ImGui::Text("Shunt resistance: %f mOhm", diagnostic.shuntResistance);
            ImGui::Text("GPIO Mode: %s", diagnostic.gpioModeON.c_str());

            ImGui::SeparatorText("CAN");

            ImGui::SeparatorText("ACTUATOR");
        }

        if (testOngoing)
            ImGui::EndDisabled();
    }
    ImGui::EndChild();
    GuiStyle::endChildOuterStyle();
}

void Diagnostics::drawErrorInfoMenu()
{
    GuiStyle::childOuterStyle();
    if (ImGui::BeginChild("MD Error Menu",
                          ImVec2(0, -1),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                          GuiStyle::flagsBackMenu))
    {
        bool testOngoing = m_data->testOngoing;

        if (testOngoing)
            ImGui::BeginDisabled();

        ImGui::PushFont(nullptr, GuiStyle::headerFontSize);
        ImGui::Text("Error Info");
        ImGui::PopFont();

        ImGui::Text("Main encoder");

        if (testOngoing)
            ImGui::EndDisabled();
    }
    ImGui::EndChild();
    GuiStyle::endChildOuterStyle();
}

/*

Buttons

*/

void Diagnostics::drawSelectMDButton()
{
    mab::canId_t chosenID = m_data->selectedMDForDiagnostics;
    bool         noMDs    = m_data->mdStatus.empty();

    if (noMDs)
    {
        chosenIDstr = "No MDs available.";
        ImGui::BeginDisabled();
    }
    else if (!selectedMDForDiagnostics)
    {
        chosenIDstr = "Select Your MD";
    }

    GuiStyle::comboStyle("MD Select");
    ImGui::SetNextItemWidth(GuiStyle::leftMenuBarWidth - 2 * GuiStyle::leftMenuPadding);
    if (ImGui::BeginCombo("##MD Select Diagnostics", chosenIDstr.c_str()))
    {
        if (ImGui::Selectable("None"))
        {
            m_data->selectedMDForDiagnostics = 0;
            selectedMDForDiagnostics         = false;
        }
        char name[16];
        for (size_t i = 0; i < m_data->mdStatus.size(); i++)
        {
            mab::canId_t id = m_data->mdStatus[i].id;

            snprintf(name, sizeof(name), "MD%u", (unsigned)id);

            bool isChosen = (chosenID == id);

            if (ImGui::Selectable(name, isChosen))
            {
                chosenIDstr                                 = name;
                m_data->selectedMDForDiagnostics            = id;
                m_data->buttonSelectMDForDiagnosticsPressed = true;
                selectedMDForDiagnostics                    = true;
            }
            if (isChosen)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    GuiStyle::endComboStyle();

    if (noMDs)
        ImGui::EndDisabled();
}