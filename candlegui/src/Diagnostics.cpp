#include "Diagnostics.hpp"
#include <memory>
#include "GuiStyle.hpp"
#include "commonMemory.hpp"
#include "imgui.h"
#include "mab_types.hpp"

Diagnostics::Diagnostics(std::shared_ptr<commonMemory_S> commonMemory,
                         std::shared_ptr<globalMemory_S> globalMemory,
                         ImGuiIO&                        io)
    : m_data(commonMemory), m_global(globalMemory), m_io(io)
{
}

void Diagnostics::drawDiagnosticsMenu()
{
    drawMDConfigurationMenu();

    ImGui::SameLine();
    const float halfAvail =
        (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    diagnosticsWindowWidth = std::floor(std::max(halfAvail, diagnosticsMinPanelWidth));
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
        ImGui::PushFont(nullptr, GuiStyle::headerFontSize);
        ImGui::Text("MD Configuration");
        ImGui::PopFont();

        drawSelectMDButton();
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
        mab::canId_t  currentlyDiagnosedID = m_data->selectedMDForDiagnosticsID;
        Diagnostics_S diagnostic;
        {
            std::lock_guard<std::mutex> lock(m_data->mtx);
            diagnostic = m_data->diagnostics_S;
        }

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
            ImGui::Text("Shunt resistance: %.1f mOhm", diagnostic.shuntResistance);
            ImGui::Text("GPIO Mode: %s", diagnostic.gpioModeON.c_str());

            ImGui::SeparatorText("CAN");
            ImGui::Text("Datarate: %d Mbps", diagnostic.baudRate);
            ImGui::Text("Timeout: %d ms", diagnostic.canTimeout);

            ImGui::SeparatorText("ACTUATOR");
            float ratio = diagnostic.gearRatio;
            if (ratio != 0.0f)
                ImGui::Text("Gear ratio: %f (%.0f:1)", ratio, 1.0f / ratio);
            else
                ImGui::Text("Gear ratio: --");
            ImGui::Text("Pole pairs: %d", diagnostic.polePairs);
            ImGui::Text("Kt: %.4f Nm/A | KV: %.0f rpm/V", diagnostic.Kt, diagnostic.KV);
            ImGui::Text("R: %.3f Ohm | L: %.6f H", diagnostic.R, diagnostic.L);
            ImGui::Text("Torque bandwidth: %d Hz", diagnostic.torqueBandwidth);
            ImGui::Text("Max current: %.1f A", diagnostic.maxCurrent);
            ImGui::Text("Max motor temperature: %d *C", diagnostic.maxMotorTemperature);
            ImGui::Text("Calibration mode: %s", diagnostic.calibrationMode.c_str());

            ImGui::SeparatorText("MAIN encoder");
            ImGui::Text("Main encoder: %s", diagnostic.mainEncoder.c_str());

            ImGui::SeparatorText("AUX encoder");
            ImGui::Text("Auxilary encoder: %s", diagnostic.auxEncoder.c_str());
            if (diagnostic.auxEncoderPresent)
            {
                ImGui::Text("Calibration mode: %s", diagnostic.auxCalibrationMode.c_str());
                ImGui::Text("Operation mode: %s", diagnostic.auxOperationMode.c_str());
                ImGui::Text("Position: %.2f rad", diagnostic.auxPosition);
                ImGui::Text("Velocity: %.1f rad/s", diagnostic.auxVelocity);
            }

            ImGui::SeparatorText("Motion");
            ImGui::Text("Max torque: %.2f Nm", diagnostic.maxTorque);
            ImGui::Text("Max acceleration: %.2f rad/s^2", diagnostic.maxAcceleration);
            ImGui::Text("Max deceleration: %.2f rad/s^2", diagnostic.maxDeceleration);
            ImGui::Text("Max velocity: %.2f rad/s", diagnostic.maxVelocity);
            if (diagnostic.positionLimitOn)
            {
                ImGui::Text("Position limit min: %.2f rad", diagnostic.posLimitMin);
                ImGui::Text("Position limit max: %.2f rad", diagnostic.posLimitMax);
            }
            else
            {
                ImGui::Text("Position limit: OFF");
            }
        }
    }
    ImGui::EndChild();
    GuiStyle::endChildOuterStyle();
}

void Diagnostics::drawErrorInfoMenu()
{
    const float width =
        std::floor(std::max(ImGui::GetContentRegionAvail().x, GuiStyle::minPanelWidth));
    GuiStyle::childOuterStyle();
    if (ImGui::BeginChild("MD Error Menu",
                          ImVec2(width, -1),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                          GuiStyle::flagsBackMenu))
    {
        mab::canId_t currentlyDiagnosedID = m_data->selectedMDForDiagnosticsID;
        ErrorsInfo_S errorInfo;
        {
            std::lock_guard<std::mutex> lock(m_data->mtx);
            errorInfo = m_data->errorInfo_s;
        }

        ImGui::PushFont(nullptr, GuiStyle::headerFontSize);
        ImGui::Text("Errors Info");
        ImGui::PopFont();

        if (currentlyDiagnosedID == 0)
        {
            ImGui::TextDisabled("Select an MD to see errors.");
        }
        else
        {
            auto drawStatus = [](const char* label, const StatusInfo_S& status)
            {
                if (!status.available)
                {
                    ImGui::TextDisabled("%s: N/A", label);
                    return;
                }
                if (status.statusName == "NONE")
                {
                    ImGui::TextDisabled("%s: NONE", label);
                    return;
                }
                static const ImVec4 colors[] = {
                    GuiStyle::greenColor, GuiStyle::yellowColor, GuiStyle::redColor};
                ImGui::Text("%s: 0x%X", label, status.info);
                ImGui::SameLine();
                ImGui::TextColored(colors[status.level], "(%s)", status.statusName.c_str());
            };

            drawStatus("Main encoder error", errorInfo.mainEncoder);
            if (errorInfo.auxEncoderPresent)
                drawStatus("Aux encoder error", errorInfo.auxEncoder);
            drawStatus("Calibration status", errorInfo.calibration);
            drawStatus("Bridge status", errorInfo.bridge);
            drawStatus("Hardware status", errorInfo.hardware);
            drawStatus("Communication status", errorInfo.communication);
            drawStatus("Motion status", errorInfo.motion);
            drawStatus("Misc status", errorInfo.misc);
            drawStatus("Config status", errorInfo.config);

            drawClearErrorsButton();
        }
    }
    ImGui::EndChild();
    GuiStyle::endChildOuterStyle();
}

/*

Buttons

*/

void Diagnostics::drawSelectMDButton()
{
    bool testOngoing        = m_data->testOngoing;
    bool noMDs              = m_data->mdStatus.empty();
    bool buttonEstopPressed = m_global->estopButtonPressed;
    bool disabled           = noMDs || testOngoing || buttonEstopPressed;

    if (testOngoing)
    {
        if (m_data->selectedMDForDiagnosticsID != m_data->chosenID)
        {
            m_data->selectedMDForDiagnosticsID          = m_data->chosenID;
            m_data->buttonSelectMDForDiagnosticsPressed = true;
        }
        selectedMDForDiagnostics = true;
    }

    const mab::canId_t chosenID = m_data->selectedMDForDiagnosticsID;

    if (noMDs)
        chosenIDstr = "No MDs available.";
    else if (!selectedMDForDiagnostics)
        chosenIDstr = "Select Your MD";
    else
        chosenIDstr = "MD" + std::to_string(chosenID);

    ImGui::BeginDisabled(disabled);
    GuiStyle::comboStyle("MD Select");
    ImGui::SetNextItemWidth(GuiStyle::leftMenuBarWidth - 2 * GuiStyle::leftMenuPadding);
    if (ImGui::BeginCombo("##MD Select Diagnostics", chosenIDstr.c_str()))
    {
        if (ImGui::Selectable("None"))
        {
            m_data->selectedMDForDiagnosticsID = 0;
            selectedMDForDiagnostics           = false;
        }

        for (size_t i = 0; i < m_data->mdStatus.size(); i++)
        {
            const mab::canId_t id       = m_data->mdStatus[i].id;
            const std::string  name     = "MD" + std::to_string(id);
            bool               isChosen = (chosenID == id);

            if (ImGui::Selectable(name.c_str(), isChosen))
            {
                chosenIDstr                                 = name;
                m_data->selectedMDForDiagnosticsID          = id;
                m_data->buttonSelectMDForDiagnosticsPressed = true;
                selectedMDForDiagnostics                    = true;
            }
            if (isChosen)
                ImGui::SetItemDefaultFocus();
        }

        ImGui::EndCombo();
    }
    GuiStyle::endComboStyle();
    ImGui::EndDisabled();
}

void Diagnostics::drawClearErrorsButton()
{
    GuiStyle::buttonStyle();
    if (ImGui::Button("Clear Errors", ImVec2(0, GuiStyle::smallButtonHeight)))
    {
        m_data->buttonClearErrorsDiagnosedPressed = true;
    }
    GuiStyle::endButtonStyle();
}