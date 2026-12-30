#pragma once
#include <memory>
#include <string>
#include <vector>
#include "GuiStyle.hpp"
#include "candle_types.hpp"
#include "commonMemory.hpp"
#include "imgui.h"
#include "mab_types.hpp"

class TestScript
{
  public:
    TestScript(std::shared_ptr<commonMemory_S> commonMemory,
               std::shared_ptr<globalMemory_S> globalMemory,
               ImGuiIO&                        io);

    void drawTestScriptMenu();

    void setData(std::shared_ptr<commonMemory_S> data)
    {
        m_data = data;
    }

  private:
    std::shared_ptr<commonMemory_S> m_data;
    std::shared_ptr<globalMemory_S> m_global;
    ImGuiIO&                        m_io;

    // Blocks
    enum CodeGroupType_E
    {
        GROUP_SETTERS,  // 0
        GROUP_CONTROL,  // 1
        GROUP_MOTION,   // 2
        GROUP_COUNTER
    };
    const char* groupNames[CodeGroupType_E::GROUP_COUNTER] = {"Setters",  // 1
                                                              "Control",  // 2
                                                              "Motion"};  // 3

    const char* blockNames[CodeBlockType_E::COUNT] = {"Move to position",       // 0
                                                      "Move with velocity",     // 1
                                                      "Move with torque",       // 2
                                                      "Repeat N Times",         // 3
                                                      "End repeat",             // 4
                                                      "Wait",                   // 5
                                                      "Add MDs",                // 6
                                                      "Set mode",               // 7
                                                      "Set gains",              // 8
                                                      "Repeat For N Seconds"};  // 9

    CodeGroupType_E blockGroup[CodeBlockType_E::COUNT] = {
        GROUP_MOTION,   // MOVE_TO_POSITION
        GROUP_MOTION,   // MOVE_VELOCITY
        GROUP_MOTION,   // MOVE_TORQUE
        GROUP_CONTROL,  // REPEAT_N_TIMES
        GROUP_CONTROL,  // REPEAT_END
        GROUP_CONTROL,  // WAIT
        GROUP_SETTERS,  // ADD_MDS
        GROUP_SETTERS,  // SET_MODE
        GROUP_SETTERS,  // SET_GAINS
        GROUP_CONTROL   // REPEAT_FOR_TIME
    };

    struct CodeBlock_S
    {
        CodeBlockType_E type;

        Task_S task;

        mab::canId_t id;

        ImVec2 guiSize = ImVec2(0, 0);
    };

    struct OpenRepeat
    {
        int    startIndex;
        ImVec2 headerMin;
        ImVec2 headerMax;
    };

    struct BlockLayout
    {
        float top;
        float bottom;
        int   slotDepth;
    };

    static constexpr mab::MdMode_E modes[] = {
        mab::MdMode_E::IDLE,
        mab::MdMode_E::POSITION_PID,
        mab::MdMode_E::VELOCITY_PID,
        mab::MdMode_E::RAW_TORQUE,
        mab::MdMode_E::IMPEDANCE,
        mab::MdMode_E::POSITION_PROFILE,
        mab::MdMode_E::VELOCITY_PROFILE,
    };

    std::vector<CodeBlock_S> script;
    int                      selected = -1;
    int                      deleteAt = -1;

    const float spacingBetweenBlocks = 8.0f;
    const float blockComboPadding_y  = 4.0f;
    const float footerHeight         = 8.0f;
    const float indentInRepeatLoop   = 20.0f;
    const float gridMargin_x         = 10.0f;
    const float maxWaitTime          = 60.0f;

    // Test Script Draw Functions
    void drawSelectBlocksMenu();
    void drawMainScriptMenu();
    void drawCodeDetailsMenu();

    // Button Draw Functions
    void drawStartInstructionButton();
    void drawStopInstructionButton();

    // Block Draw Functions
    void drawBlockContent(CodeBlock_S& block, float footerWidth);

    void drawMoveToPosFunction(CodeBlock_S& block);
    void drawMoveWithVelFunction(CodeBlock_S& block);
    void drawMoveWithTrqFunction(CodeBlock_S& block);
    void drawRepeatNTimesFunction(CodeBlock_S& block);
    void drawRepeatForNSecondsFunction(CodeBlock_S& block);
    void drawWaitFunction(CodeBlock_S& block);
    void drawControlFunction();
    void drawSetterFunction();
    void drawAddMDsFunction(CodeBlock_S& block);
    void drawSetModeFunction(CodeBlock_S& block);
    void drawSetGainsFunction(CodeBlock_S& block);

    // Block Details
    void drawMoveDetails(CodeBlock_S& block);

    // Helper Functions
    bool        isLoopHeader(CodeBlockType_E type);
    void        chooseButtonStyle(CodeGroupType_E group);
    ImVec4      getGroupColor(CodeGroupType_E group);
    std::string getModeName(mab::MdMode_E& modeName);
    int         findLoopEnd(int start);
    void        drawBlockBackground(ImDrawList*     dl,
                                    ImVec2          mn,
                                    ImVec2          mx,
                                    CodeGroupType_E group,
                                    bool            isSelected,
                                    bool            isRunning);
    void        drawRepeatShape(ImDrawList* dl,
                                ImVec2      headerMin,
                                ImVec2      headerMax,
                                ImVec2      footerMin,
                                ImVec2      footerMax,
                                bool        isSelected,
                                bool        isRunning);

    void                      drawMDSelectCombo(mab::canId_t&                    id,
                                                std::string&                     group,
                                                const std::vector<mab::canId_t>& usedIds,
                                                const std::vector<std::string>&  usedGroups);
    std::vector<mab::canId_t> getFullMDsList(const Task_S& task);
};
