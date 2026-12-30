#include "TestScript.hpp"
#include <cstddef>
#include <mutex>
#include <string>
#include <vector>
#include "GuiStyle.hpp"
#include "commonMemory.hpp"
#include "imgui.h"
#include "mab_types.hpp"

TestScript::TestScript(std::shared_ptr<commonMemory_S> commonMemory,
                       std::shared_ptr<globalMemory_S> globalMemory,
                       ImGuiIO&                        io)
    : m_data(commonMemory), m_global(globalMemory), m_io(io)
{
}

/*

Main Window display

*/

void TestScript::drawTestScriptMenu()
{
    drawSelectBlocksMenu();
    ImGui::SameLine();

    drawMainScriptMenu();
    ImGui::SameLine();

    if (selected != -1)
        drawCodeDetailsMenu();
}

/*

Test Script Draw Functions

*/

void TestScript::drawSelectBlocksMenu()
{
    GuiStyle::childOuterStyle();
    if (ImGui::BeginChild("##Code Blocks Selection",
                          ImVec2(GuiStyle::leftMenuBarWidth, -1),
                          ImGuiChildFlags_Borders,
                          GuiStyle::flagsBackMenu))
    {
        bool instructionStarted = m_data->instructionStarted;
        bool disabled           = instructionStarted;

        ImGui::BeginDisabled(disabled);

        ImGui::PushFont(nullptr, GuiStyle::headerFontSize);
        ImGui::Text("Code Blocks Selection");
        ImGui::PopFont();

        ImGui::SameLine();
        GuiStyle::drawHelper("Drag code blocks onto the grid to build your program.");

        for (int group = 0; group < CodeGroupType_E::GROUP_COUNTER; group++)
        {
            ImGui::Text("%s", groupNames[group]);

            for (int blockType = 0; blockType < CodeBlockType_E::COUNT; blockType++)
            {
                if (blockGroup[blockType] != group)
                    continue;

                if (blockType == CodeBlockType_E::REPEAT_END)
                    continue;

                chooseButtonStyle(blockGroup[blockType]);
                ImGui::Button(blockNames[blockType], ImVec2(-1, GuiStyle::mediumButtonHeight));
                GuiStyle::endButtonStyle();

                if (ImGui::BeginDragDropSource())
                {
                    ImGui::SetDragDropPayload("NEW_BLOCK", &blockType, sizeof(int));
                    ImGui::Text("%s", blockNames[blockType]);
                    ImGui::EndDragDropSource();
                }
            }
        }
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
    GuiStyle::endChildOuterStyle();
}

void TestScript::drawMainScriptMenu()
{
    GuiStyle::childOuterStyle();
    if (ImGui::BeginChild("##Main Script Menu",
                          ImVec2(GuiStyle::middleWindowWidth, -1),
                          ImGuiChildFlags_Borders,
                          GuiStyle::flagsBackMenu))
    {
        bool testOngoing        = m_data->testOngoing;
        bool instructionStarted = m_data->instructionOngoing;
        bool discoverOngoing    = m_data->discoverOngoing;
        bool buttonEstopPressed = m_global->estopButtonPressed;
        bool recording          = m_global->recordDuringScriptTest.load();
        bool disabled = testOngoing || instructionStarted || discoverOngoing || buttonEstopPressed;
        bool clickedOnBlock = false;
        int  moveFrom = -1, moveTo = -1, insertType = -1, insertAt = -1;
        int  hoverSlot   = -1;
        int  runningTask = -1;

        {
            std::lock_guard<std::mutex> lock(m_data->mtx);
            if (m_data->instructionOngoing)
                runningTask = m_data->currentTask;
        }

        ImGui::PushFont(nullptr, GuiStyle::headerFontSize);
        const float offsetForText = (GuiStyle::mediumButtonHeight - ImGui::GetFontSize()) * 0.5f;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, offsetForText));
        ImGui::AlignTextToFramePadding();
        ImGui::PopStyleVar();
        ImGui::Text("Create Your Instruction");
        ImGui::PopFont();

        ImGui::BeginDisabled(disabled);

        ImGui::SameLine();
        drawStartInstructionButton();

        ImGui::SameLine();
        drawStopInstructionButton();

        ImGui::SameLine();
        GuiStyle::checkboxStyle();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                             (GuiStyle::mediumButtonHeight - ImGui::GetFrameHeight()) * 0.5f);
        if (ImGui::Checkbox("##Enable recording", &recording))
            m_global->recordDuringScriptTest.store(recording);
        GuiStyle::endCheckboxStyle();

        ImGui::SameLine();
        ImGui::Text("Record Test");

        ImGui::EndDisabled();

        if (ImGui::BeginChild(
                "##ScriptBackground", ImGui::GetContentRegionAvail(), ImGuiChildFlags_None))
        {
            const float pad_x = GuiStyle::insideWindowPadding_x;

            bool gridHovered =
                ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);

            ImVec2 windowPos  = ImGui::GetWindowPos();
            ImVec2 windowSize = ImGui::GetWindowSize();

            GuiStyle::scriptSpaceStyle(
                windowPos, ImVec2(windowPos.x + windowSize.x, windowPos.y + windowSize.y));

            ImVec2 gridPos             = ImGui::GetCursorScreenPos();
            float  nextBlockPosition_y = gridPos.y + GuiStyle::insideWindowPadding_y;

            std::vector<OpenRepeat>  openRepeats;
            std::vector<BlockLayout> blockLayout;

            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->ChannelsSplit(2);
            dl->ChannelsSetCurrent(1);

            for (int blockNumber = 0; blockNumber < (int)script.size(); blockNumber++)
            {
                CodeBlock_S& block = script[blockNumber];

                int depth     = (int)openRepeats.size();
                int slotDepth = depth;
                if (block.type == CodeBlockType_E::REPEAT_END && depth > 0)
                    depth--;

                ImGui::SetCursorScreenPos(
                    ImVec2(gridPos.x + gridMargin_x + pad_x + depth * indentInRepeatLoop,
                           nextBlockPosition_y));
                ImGui::PushID(blockNumber);

                ImVec2 blockPos = ImGui::GetCursorScreenPos();

                ImVec2 dragSize = ImVec2(std::max(1.0f, block.guiSize.x + 2 * pad_x),
                                         std::max(1.0f, block.guiSize.y + 2 * pad_x));

                ImGui::SetCursorScreenPos(ImVec2(blockPos.x - pad_x, blockPos.y - pad_x));
                ImGui::SetNextItemAllowOverlap();
                ImGui::InvisibleButton("##blockDrag", dragSize);

                if (block.type != CodeBlockType_E::REPEAT_END &&
                    ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip))
                {
                    ImGui::SetDragDropPayload("MOVE_BLOCK", &blockNumber, sizeof(int));
                    ImGui::EndDragDropSource();
                }

                float footerWidth = openRepeats.empty() ? 60.0f
                                                        : openRepeats.back().headerMax.x -
                                                              openRepeats.back().headerMin.x;
                ImGui::SetCursorScreenPos(blockPos);
                ImGui::BeginGroup();
                drawBlockContent(block, footerWidth);
                ImGui::EndGroup();

                ImVec2 minimumPos    = ImGui::GetItemRectMin();
                ImVec2 maximumPos    = ImGui::GetItemRectMax();
                ImVec2 backgroundMin = ImVec2(minimumPos.x - pad_x, minimumPos.y - pad_x);
                ImVec2 backgroundMax = ImVec2(maximumPos.x + pad_x, maximumPos.y + pad_x);
                block.guiSize        = ImGui::GetItemRectSize();

                blockLayout.push_back({backgroundMin.y, backgroundMax.y, slotDepth});

                if (isLoopHeader(block.type))
                    openRepeats.push_back({blockNumber, minimumPos, maximumPos});

                nextBlockPosition_y = maximumPos.y + 2 * pad_x + spacingBetweenBlocks;

                bool hovered =
                    gridHovered && ImGui::IsMouseHoveringRect(backgroundMin, backgroundMax);
                if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                {
                    if (block.type == CodeBlockType_E::REPEAT_END && !openRepeats.empty())
                        selected = openRepeats.back().startIndex;
                    else
                        selected = blockNumber;
                    clickedOnBlock = true;
                }

                dl->ChannelsSetCurrent(0);
                if (block.type == CodeBlockType_E::REPEAT_END && !openRepeats.empty())
                {
                    OpenRepeat& repeatBlockHeader = openRepeats.back();
                    bool        repeatRunning =
                        (runningTask == repeatBlockHeader.startIndex || runningTask == blockNumber);
                    drawRepeatShape(dl,
                                    repeatBlockHeader.headerMin,
                                    repeatBlockHeader.headerMax,
                                    minimumPos,
                                    maximumPos,
                                    selected == repeatBlockHeader.startIndex,
                                    repeatRunning);
                    openRepeats.pop_back();
                }
                else if (!isLoopHeader(block.type))
                {
                    drawBlockBackground(dl,
                                        minimumPos,
                                        maximumPos,
                                        blockGroup[block.type],
                                        selected == blockNumber,
                                        runningTask == blockNumber);
                }
                dl->ChannelsSetCurrent(1);

                ImGui::PopID();
            }

            int endSlotDepth = (int)openRepeats.size();

            dl->ChannelsSetCurrent(0);
            for (OpenRepeat& repeatBlockHeader : openRepeats)
                drawBlockBackground(dl,
                                    repeatBlockHeader.headerMin,
                                    repeatBlockHeader.headerMax,
                                    CodeGroupType_E::GROUP_CONTROL,
                                    selected == repeatBlockHeader.startIndex,
                                    runningTask == repeatBlockHeader.startIndex);
            dl->ChannelsSetCurrent(1);

            dl->ChannelsMerge();

            const ImGuiPayload* dragPayload = ImGui::GetDragDropPayload();
            bool draggingBlock = dragPayload && (dragPayload->IsDataType("NEW_BLOCK") ||
                                                 dragPayload->IsDataType("MOVE_BLOCK"));

            if (draggingBlock && gridHovered)
            {
                float mouseY = ImGui::GetMousePos().y;

                hoverSlot = (int)blockLayout.size();

                for (int blockIndex = 0; blockIndex < (int)blockLayout.size(); blockIndex++)
                {
                    float blockMiddle =
                        (blockLayout[blockIndex].top + blockLayout[blockIndex].bottom) * 0.5f;
                    if (mouseY < blockMiddle)
                    {
                        hoverSlot = blockIndex;
                        break;
                    }
                }

                if (dragPayload->IsDataType("MOVE_BLOCK"))
                {
                    int dragFrom = *(const int*)dragPayload->Data;
                    int dragEnd  = findLoopEnd(dragFrom);
                    if (hoverSlot >= dragFrom && hoverSlot <= dragEnd + 1)
                        hoverSlot = -1;
                }
            }

            if (hoverSlot >= 0)
            {
                float line_y;
                int   blocksNumber = (int)blockLayout.size();

                if (blocksNumber == 0)
                    line_y = gridPos.y + GuiStyle::insideWindowPadding_y;
                else if (hoverSlot == 0)
                    line_y = blockLayout[0].top - spacingBetweenBlocks * 0.5f;
                else if (hoverSlot == blocksNumber)
                    line_y = blockLayout[blocksNumber - 1].bottom + spacingBetweenBlocks * 0.5f;
                else
                    line_y =
                        (blockLayout[hoverSlot - 1].bottom + blockLayout[hoverSlot].top) * 0.5f;

                int lineDepth =
                    (hoverSlot < blocksNumber) ? blockLayout[hoverSlot].slotDepth : endSlotDepth;
                float line_x = gridPos.x + gridMargin_x + lineDepth * indentInRepeatLoop;

                ImU32 lineColor = IM_COL32(255, 255, 255, 255);
                dl->AddLine(
                    ImVec2(line_x, line_y), ImVec2(line_x + 200.0f, line_y), lineColor, 3.0f);
                dl->AddCircleFilled(ImVec2(line_x, line_y), 4.0f, lineColor);
            }

            ImGui::SetCursorScreenPos(ImVec2(gridPos.x, nextBlockPosition_y));
            ImGui::Dummy(ImVec2(1.0f, GuiStyle::insideWindowPadding_y));

            if (!clickedOnBlock && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && gridHovered)
                selected = -1;
        }
        ImGui::EndChild();

        if (ImGui::BeginDragDropTarget())
        {
            ImGuiDragDropFlags flags = ImGuiDragDropFlags_AcceptNoDrawDefaultRect;

            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("NEW_BLOCK", flags))
            {
                insertType = *(const int*)payload->Data;
                insertAt   = (hoverSlot >= 0) ? hoverSlot : (int)script.size();
            }
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MOVE_BLOCK", flags))
            {
                if (hoverSlot >= 0)
                {
                    moveFrom = *(const int*)payload->Data;
                    moveTo   = hoverSlot;
                }
            }
            ImGui::EndDragDropTarget();
        }

        if (deleteAt >= 0)
        {
            int deleteEnd = findLoopEnd(deleteAt);
            script.erase(script.begin() + deleteAt, script.begin() + deleteEnd + 1);

            selected = -1;
            deleteAt = -1;
        }

        if (moveFrom >= 0)
        {
            int moveEnd = findLoopEnd(moveFrom);
            int count   = moveEnd - moveFrom + 1;

            bool intoItself = (moveTo >= moveFrom && moveTo <= moveEnd + 1);
            if (!intoItself)
            {
                std::vector<CodeBlock_S> part(script.begin() + moveFrom,
                                              script.begin() + moveEnd + 1);
                script.erase(script.begin() + moveFrom, script.begin() + moveEnd + 1);

                if (moveTo > moveEnd)
                    moveTo -= count;

                script.insert(script.begin() + moveTo, part.begin(), part.end());
                selected = moveTo;
            }
        }

        if (insertType >= 0)
        {
            script.insert(script.begin() + insertAt, CodeBlock_S{(CodeBlockType_E)insertType});
            if (isLoopHeader(CodeBlockType_E(insertType)))
                script.insert(script.begin() + insertAt + 1,
                              CodeBlock_S{CodeBlockType_E::REPEAT_END});
            selected = insertAt;
        }
    }
    ImGui::EndChild();
    GuiStyle::endChildOuterStyle();
}

void TestScript::drawCodeDetailsMenu()
{
    const float width = std::max<float>(ImGui::GetContentRegionAvail().x, GuiStyle::minPanelWidth);

    GuiStyle::childOuterStyle();
    if (ImGui::BeginChild("##CodeBlockDetail",
                          ImVec2(width, -1),
                          ImGuiChildFlags_Borders,
                          GuiStyle::flagsBackMenu))
    {
        bool instructionStarted = m_data->instructionStarted;
        bool disabled           = instructionStarted;

        ImGui::BeginDisabled(disabled);

        ImGui::PushFont(nullptr, GuiStyle::headerFontSize);
        ImGui::Text("Code Block Details");
        ImGui::PopFont();

        if (selected >= 0 && selected < (int)script.size())
        {
            CodeBlock_S& block = script[selected];

            switch (block.type)
            {
                case CodeBlockType_E::MOVE_TO_POSITION:
                    drawMoveDetails(block);
                    break;
                default:
                    ImGui::Text("%s", blockNames[block.type]);
                    break;
            }
            GuiStyle::buttonCloseStyle();
            if (ImGui::Button("Delete block", ImVec2(-1, GuiStyle::mediumButtonHeight)))
                deleteAt = selected;
            GuiStyle::endButtonStyle();
        }
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
    GuiStyle::endChildOuterStyle();
}

/*

Button Draw Functions

*/

void TestScript::drawStartInstructionButton()
{
    GuiStyle::buttonStyle();
    if (ImGui::Button("Start Instruction", ImVec2(120.f, GuiStyle::mediumButtonHeight)))
    {
        std::lock_guard<std::mutex> lock(m_data->mtx);

        int numberOfTasks = (int)script.size();
        if (numberOfTasks > Task_S::MAX_TASKS)
            numberOfTasks = Task_S::MAX_TASKS;

        for (int i = 0; i < numberOfTasks; i++)
        {
            m_data->scriptTasks[i]      = script[i].task;
            m_data->scriptTasks[i].type = script[i].type;

            if (script[i].type == CodeBlockType_E::ADD_MDS)
            {
                m_data->scriptTasks[i].mdIds = getFullMDsList(script[i].task);
                m_data->scriptTasks[i].groupNames.clear();
            }
        }

        for (int i = 0; i < numberOfTasks; i++)
        {
            if (isLoopHeader(script[i].type))
            {
                int end                         = findLoopEnd(i);
                m_data->scriptTasks[i].jumpTo   = end;
                m_data->scriptTasks[end].jumpTo = i;
            }
        }

        m_data->scriptTaskCounter  = numberOfTasks;
        m_data->instructionStarted = true;
    }

    GuiStyle::endButtonStyle();
}

void TestScript::drawStopInstructionButton()
{
    GuiStyle::buttonCloseStyle();
    if (ImGui::Button("Stop Instruction", ImVec2(120.f, GuiStyle::mediumButtonHeight)))
    {
        std::lock_guard<std::mutex> lock(m_data->mtx);

        m_data->instructionStopped = true;
    }

    GuiStyle::endButtonStyle();
}

/*

Block Draw Functions

*/

void TestScript::drawBlockContent(CodeBlock_S& block, float footerWidth)
{
    switch (block.type)
    {
        case CodeBlockType_E::MOVE_TO_POSITION:
            drawMoveToPosFunction(block);
            break;
        case CodeBlockType_E::MOVE_VELOCITY:
            drawMoveWithVelFunction(block);
            break;
        case CodeBlockType_E::MOVE_TORQUE:
            drawMoveWithTrqFunction(block);
            break;
        case CodeBlockType_E::REPEAT_N_TIMES:
            drawRepeatNTimesFunction(block);
            break;
        case CodeBlockType_E::REPEAT_FOR_TIME:
            drawRepeatForNSecondsFunction(block);
            break;
        case CodeBlockType_E::WAIT:
            drawWaitFunction(block);
            break;
        case CodeBlockType_E::REPEAT_END:
            ImGui::Dummy(ImVec2(footerWidth, footerHeight));
            break;
        case CodeBlockType_E::ADD_MDS:
            drawAddMDsFunction(block);
            break;
        case CodeBlockType_E::SET_MODE:
            drawSetModeFunction(block);
            break;
        case CodeBlockType_E::SET_GAINS:
            drawSetGainsFunction(block);
            break;
        default:
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%s", blockNames[block.type]);
            break;
    }
}

void TestScript::drawMoveToPosFunction(CodeBlock_S& block)
{
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Move MD to position");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputFloat("##pos", &block.task.movePosition, 0.0f, 0.0f, "%.2f");

    ImGui::SameLine();
    ImGui::Text("rad with position margin");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputFloat("##pos_window", &block.task.setWindowPosition, 0.0f, 0.0f, "%.2f");

    ImGui::SameLine();
    ImGui::Text("rad");
}

void TestScript::drawMoveWithVelFunction(CodeBlock_S& block)
{
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Move MD with velocity");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputFloat("##vel", &block.task.moveVelocity, 0.0f, 0.0f, "%.2f");

    ImGui::SameLine();
    ImGui::Text("rad/s with velocity margin");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputFloat("##vel_window", &block.task.setWindowVelocity, 0.0f, 0.0f, "%.2f");

    ImGui::SameLine();
    ImGui::Text("rad/s");
}

void TestScript::drawMoveWithTrqFunction(CodeBlock_S& block)
{
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Move MD with torque");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputFloat("##trq", &block.task.moveTorque, 0.0f, 0.0f, "%.2f");

    ImGui::SameLine();
    ImGui::Text("Nm");
}

void TestScript::drawRepeatNTimesFunction(CodeBlock_S& block)
{
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Repeat");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputInt("##n_times", &block.task.repeatNumber, 0.0f, 0.0f);
    if (block.task.repeatNumber < 1)
        block.task.repeatNumber = 1;

    ImGui::SameLine();
    ImGui::Text("times");
}

void TestScript::drawRepeatForNSecondsFunction(CodeBlock_S& block)
{
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Repeat For");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputFloat("##n_seconds", &block.task.waitTime, 0.0f, 0.0f);
    if (block.task.waitTime < 1)
        block.task.waitTime = 1;

    ImGui::SameLine();
    ImGui::Text("seconds");
}

void TestScript::drawWaitFunction(CodeBlock_S& block)
{
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Wait for");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputFloat("##n_times", &block.task.waitTime, 0.0f, 0.0f);
    if (block.task.waitTime < 0.0f)
        block.task.waitTime = 0.0f;
    if (block.task.waitTime > maxWaitTime)
        block.task.waitTime = maxWaitTime;

    ImGui::SameLine();
    ImGui::Text("seconds");
}

void TestScript::drawAddMDsFunction(CodeBlock_S& block)
{
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Use MDs");

    block.task.groupNames.resize(block.task.mdIds.size());

    int removeAt = -1;

    for (int i = 0; i < (int)block.task.mdIds.size(); i++)
    {
        ImGui::PushID(i);

        ImGui::SameLine();
        drawMDSelectCombo(
            block.task.mdIds[i], block.task.groupNames[i], block.task.mdIds, block.task.groupNames);

        ImGui::SameLine();
        GuiStyle::buttonCloseStyle();
        if (ImGui::Button("x"))
            removeAt = i;
        GuiStyle::endButtonStyle();

        ImGui::PopID();
    }

    if (removeAt >= 0)
    {
        block.task.mdIds.erase(block.task.mdIds.begin() + removeAt);
        block.task.groupNames.erase(block.task.groupNames.begin() + removeAt);
    }

    ImGui::SameLine();
    GuiStyle::buttonStyle();
    if (ImGui::Button("+ add"))
    {
        std::lock_guard<std::mutex> lock(m_data->mtx);
        for (const MDStatus_S& md : m_data->mdStatus)
        {
            if (std::find(block.task.mdIds.begin(), block.task.mdIds.end(), md.id) ==
                block.task.mdIds.end())
            {
                block.task.mdIds.push_back(md.id);
                break;
            }
        }
    }
    GuiStyle::endButtonStyle();

    ImGui::SameLine();
    ImGui::Text("for the test");
}

void TestScript::drawSetModeFunction(CodeBlock_S& block)
{
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Set MD mode to");

    ImGui::SameLine();
    GuiStyle::comboStyle(nullptr, blockComboPadding_y);
    ImGui::SetNextItemWidth(130);
    if (ImGui::BeginCombo("##Select MD mode", getModeName(block.task.setMode).c_str()))
    {
        for (mab::MdMode_E mode : modes)
        {
            if (ImGui::Selectable(getModeName(mode).c_str(), block.task.setMode == mode))
                block.task.setMode = mode;
        }

        ImGui::EndCombo();
    }
    GuiStyle::endComboStyle();
}

void TestScript::drawSetGainsFunction(CodeBlock_S& block)
{
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Set kp");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputFloat("##kp_block", &block.task.setKp, 0.0f, 0.0f, "%.2f");

    ImGui::SameLine();
    ImGui::Text("ki");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputFloat("##ki_block", &block.task.setKi, 0.0f, 0.0f, "%.2f");

    ImGui::SameLine();
    ImGui::Text("kd");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70);
    ImGui::InputFloat("##kd_block", &block.task.setKd, 0.0f, 0.0f, "%.2f");

    ImGui::SameLine();
    ImGui::Text("gains");
}

/*

 Block Details

*/

void TestScript::drawMoveDetails(CodeBlock_S& block)
{
    ImGui::Text("%s", std::to_string(block.task.movePosition).c_str());
}

/*

Helper Functions

*/

bool TestScript::isLoopHeader(CodeBlockType_E type)
{
    return type == CodeBlockType_E::REPEAT_N_TIMES || type == CodeBlockType_E::REPEAT_FOR_TIME;
}

void TestScript::chooseButtonStyle(CodeGroupType_E group)
{
    switch (group)
    {
        case CodeGroupType_E::GROUP_MOTION:
            GuiStyle::buttonMotionStyle();
            break;
        case CodeGroupType_E::GROUP_CONTROL:
            GuiStyle::buttonControlStyle();
            break;
        case CodeGroupType_E::GROUP_SETTERS:
            GuiStyle::buttonSetterStyle();
            break;
        default:
            break;
    }
}

ImVec4 TestScript::getGroupColor(CodeGroupType_E group)
{
    switch (group)
    {
        case CodeGroupType_E::GROUP_MOTION:
            return GuiStyle::buttonMotionColor;
            break;
        case CodeGroupType_E::GROUP_CONTROL:
            return GuiStyle::buttonControlColor;
            break;
        case CodeGroupType_E::GROUP_SETTERS:
            return GuiStyle::buttonSetterColor;
            break;
        default:
            return GuiStyle::transparent;
            break;
    }
}

std::string TestScript::getModeName(mab::MdMode_E& modeName)
{
    std::string modeNameStr = "None";
    switch (modeName)
    {
        case mab::MdMode_E::VELOCITY_PID:
            modeNameStr = "Velocity PID";
            break;
        case mab::MdMode_E::POSITION_PID:
            modeNameStr = "Position PID";
            break;
        case mab::MdMode_E::VELOCITY_PROFILE:
            modeNameStr = "Velocity PROFILE";
            break;
        case mab::MdMode_E::POSITION_PROFILE:
            modeNameStr = "Position PROFILE";
            break;
        case mab::MdMode_E::IMPEDANCE:
            modeNameStr = "Impedance";
            break;
        case mab::MdMode_E::RAW_TORQUE:
            modeNameStr = "Raw Torque";
            break;
        default:
            break;
    }
    return modeNameStr;
}

int TestScript::findLoopEnd(int start)
{
    if (!isLoopHeader(script[start].type))
        return start;

    int openedRepeatLoops = 0;
    for (int blockIndex = start; blockIndex < (int)script.size(); blockIndex++)
    {
        if (isLoopHeader(script[blockIndex].type))
            openedRepeatLoops++;
        else if (script[blockIndex].type == CodeBlockType_E::REPEAT_END)
        {
            openedRepeatLoops--;
            if (openedRepeatLoops == 0)
                return blockIndex;
        }
    }
    return (int)script.size() - 1;
}

void TestScript::drawBlockBackground(ImDrawList*     dl,
                                     ImVec2          minimumPos,
                                     ImVec2          maximumPos,
                                     CodeGroupType_E group,
                                     bool            isSelected,
                                     bool            isRunning)
{
    const float pad_x = GuiStyle::insideWindowPadding_x;

    minimumPos = ImVec2(minimumPos.x - pad_x, minimumPos.y - pad_x);
    maximumPos = ImVec2(maximumPos.x + pad_x, maximumPos.y + pad_x);

    ImU32 col      = ImGui::ColorConvertFloat4ToU32(getGroupColor(group));
    float rounding = 0.0f;

    switch (group)
    {
        case CodeGroupType_E::GROUP_MOTION:
            rounding = 6.0f;
            dl->AddRectFilled(minimumPos, maximumPos, col, rounding);
            break;

        case CodeGroupType_E::GROUP_CONTROL:
            rounding = 4.0f;
            dl->AddRectFilled(minimumPos, maximumPos, IM_COL32(40, 40, 45, 255), rounding);
            dl->AddRectFilled(minimumPos,
                              ImVec2(minimumPos.x + 4.0f, maximumPos.y),
                              col,
                              rounding,
                              ImDrawFlags_RoundCornersLeft);
            break;

        case CodeGroupType_E::GROUP_SETTERS:
            rounding = (maximumPos.y - minimumPos.y) * 0.5f;
            dl->AddRectFilled(minimumPos, maximumPos, col, rounding);
            break;

        default:
            dl->AddRectFilled(minimumPos, maximumPos, col);
            break;
    }

    if (isSelected)
        dl->AddRect(minimumPos, maximumPos, IM_COL32(255, 255, 255, 255), rounding, 0, 2.0f);
    if (isRunning)
        dl->AddRect(minimumPos, maximumPos, IM_COL32(80, 255, 120, 255), rounding, 0, 3.0f);
}

void TestScript::drawRepeatShape(ImDrawList* dl,
                                 ImVec2      headerMin,
                                 ImVec2      headerMax,
                                 ImVec2      footerMin,
                                 ImVec2      footerMax,
                                 bool        isSelected,
                                 bool        isRunning)
{
    const float pad_x    = GuiStyle::insideWindowPadding_x;
    const float barWidth = 12.0f;
    ImU32       col = ImGui::ColorConvertFloat4ToU32(getGroupColor(CodeGroupType_E::GROUP_CONTROL));

    ImVec2 top0 = ImVec2(headerMin.x - pad_x, headerMin.y - pad_x);
    ImVec2 top1 = ImVec2(headerMax.x + pad_x, headerMax.y + pad_x);
    ImVec2 bot0 = ImVec2(footerMin.x - pad_x, footerMin.y - pad_x);
    ImVec2 bot1 = ImVec2(footerMax.x + pad_x, footerMax.y + pad_x);

    dl->AddRectFilled(
        top0, top1, col, 4.0f, ImDrawFlags_RoundCornersTop | ImDrawFlags_RoundCornersBottomRight);
    dl->AddRectFilled(ImVec2(top0.x, top1.y - 1.0f), ImVec2(top0.x + barWidth, bot0.y + 1.0f), col);
    dl->AddRectFilled(
        bot0, bot1, col, 4.0f, ImDrawFlags_RoundCornersBottom | ImDrawFlags_RoundCornersTopRight);

    if (isSelected)
        dl->AddRect(top0, top1, IM_COL32(255, 255, 255, 255), 4.0f, 0, 2.0f);
}

void TestScript::drawMDSelectCombo(mab::canId_t&                    id,
                                   std::string&                     group,
                                   const std::vector<mab::canId_t>& usedIds,
                                   const std::vector<std::string>&  usedGroups)
{
    const std::string display = group.empty() ? std::to_string(id) : group;

    ImGuiComboFlags flags = group.empty() ? 0 : ImGuiComboFlags_WidthFitPreview;
    if (group.empty())
        ImGui::SetNextItemWidth(70);

    GuiStyle::comboStyle(nullptr, blockComboPadding_y);
    if (ImGui::BeginCombo("##Select MD or Group", display.c_str(), flags))
    {
        std::lock_guard<std::mutex> lock(m_data->mtx);

        for (MDStatus_S md : m_data->mdStatus)
        {
            bool mdUsed =
                md.id != id && std::find(usedIds.begin(), usedIds.end(), md.id) != usedIds.end();
            if (mdUsed)
                continue;

            if (ImGui::Selectable(std::to_string(md.id).c_str(), group.empty() && id == md.id))
            {
                id = md.id;
                group.clear();
            }
        }

        for (MDGroup_S md : m_data->MDGroups)
        {
            bool groupUsed =
                md.groupName != group &&
                std::find(usedGroups.begin(), usedGroups.end(), md.groupName) != usedGroups.end();

            bool groupAvailable = !md.mdIds.empty() && !groupUsed;

            if (!groupAvailable)
                continue;

            if (ImGui::Selectable(md.groupName.c_str(), group == md.groupName))
            {
                group = md.groupName;
                id    = 0;
            }
        }

        ImGui::EndCombo();
    }
    GuiStyle::endComboStyle();
}

std::vector<mab::canId_t> TestScript::getFullMDsList(const Task_S& task)
{
    std::vector<mab::canId_t> fullList;

    for (size_t i = 0; i < task.mdIds.size(); i++)
    {
        bool isGroup = i < task.groupNames.size() && !task.groupNames[i].empty();

        if (!isGroup)
        {
            fullList.push_back(task.mdIds[i]);
            continue;
        }

        for (const MDGroup_S& group : m_data->MDGroups)
        {
            if (group.groupName == task.groupNames[i])
            {
                fullList.insert(fullList.end(), group.mdIds.begin(), group.mdIds.end());
                break;
            }
        }
    }

    std::sort(fullList.begin(), fullList.end());
    fullList.erase(std::unique(fullList.begin(), fullList.end()), fullList.end());

    return fullList;
}
