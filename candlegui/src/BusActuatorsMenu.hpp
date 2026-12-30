#pragma once
#include <memory>
#include <vector>

#include "commonMemory.hpp"
#include "GuiStyle.hpp"
#include "imgui.h"
#include "mab_types.hpp"

class BusActuatorMenu
{
  public:
    BusActuatorMenu(std::shared_ptr<commonMemory_S> commonMemory,
                    std::shared_ptr<globalMemory_S> globalMemory,
                    ImGuiIO&                        io);

    void drawBusActuatorMenu();
    void discoverCandles();

    void setData(std::shared_ptr<commonMemory_S> data)
    {
        m_data = data;
    }

  private:
    enum class ActionType_E
    {
        NONE,
        ADD_TO_GROUP,
        SET_LIMITS
    };
    ActionType_E chosenAction = ActionType_E::NONE;

    std::shared_ptr<commonMemory_S> m_data;
    std::shared_ptr<globalMemory_S> m_global;
    ImGuiIO&                        m_io;

    std::string defaultGroupName = "Select MD Group";
    std::string chosenGroupName  = defaultGroupName;

    // Dimensions of windows
    float candleInfoMenuHeight = 240.0f;
    float actionMenuWidth;

    // Button Dimension
    ImVec2 candleInfoButtonWidth =
        ImVec2((GuiStyle::leftMenuWideButtonWidth - (GuiStyle::insideWindowPadding_x)) / 2,
               GuiStyle::largeButtonHeight);

    // Groups
    mab::canId_t idCopy = 0;

    // Add Group Popup
    char        newGroupName[64] = "";
    std::string creatingGroupError;
    bool        addGroupPopupOpen       = false;
    bool        showAlreadyInGroupError = false;

    // Bus & Actuators draw functions
    void candleInfo();
    void interfaceInfo();
    void baudrateInfo();

    // Draw Menu
    void drawCANdleInfoMenu();
    void drawTestGroupsMenu();
    void drawFoundOnBusMenu();
    void drawActionMenu();
    void drawAddToGroupMenu();

    // Draw Buttons
    void drawScanBusButton();
    void drawDiscoverMDsButton();
    void drawCancelDiscoverMDsButton();
    void drawGroupButtons();
    void drawAddGroupButton();

    // Draw Combo
    void drawSelectCandleCombo();

    // Helper Functions
    const std::string getGroupName(mab::canId_t id);
    void              deleteFromGroup(mab::canId_t id);
    bool              groupNameCheck(const std::string& name);
    void              drawAddGroupPopup();
};