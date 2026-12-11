#pragma once

#include "commonMemory.hpp"
#include "imgui.h"
#include "GuiStyle.hpp"

class Diagnostics
{
  public:
    Diagnostics(std::shared_ptr<commonMemory_S> commonMemory, ImGuiIO& io);

    void drawDiagnosticsMenu();

  private:
    std::shared_ptr<commonMemory_S> m_data;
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