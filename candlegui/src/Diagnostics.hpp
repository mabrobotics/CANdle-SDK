#pragma once

#include "commonMemory.hpp"
#include "imgui.h"
#include "GuiStyle.hpp"

class Diagnostics
{
  public:
    Diagnostics(std::shared_ptr<commonMemory_S> commonMemory,
                std::shared_ptr<globalMemory_S> globalMemory,
                ImGuiIO&                        io);

    void drawDiagnosticsMenu();

    void setData(std::shared_ptr<commonMemory_S> data)
    {
        m_data = data;
    }

  private:
    std::shared_ptr<commonMemory_S> m_data;
    std::shared_ptr<globalMemory_S> m_global;
    ImGuiIO&                        m_io;

    // Dimensions
    float diagnosticsWindowWidth;
    float diagnosticsMinPanelWidth = 400.f;

    std::string chosenIDstr              = "Select Your MD";
    bool        selectedMDForDiagnostics = false;

    // Diagnostics Draw Functions
    void drawMDConfigurationMenu();
    void drawInfoMenu();
    void drawErrorInfoMenu();

    // Buttons
    void drawSelectMDButton();
    void drawClearErrorsButton();
};