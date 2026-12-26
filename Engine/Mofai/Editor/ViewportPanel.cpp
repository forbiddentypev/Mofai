#include "ViewportPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "ViewportPicking.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace Mofai::Editor
{
    namespace
    {
        constexpr const char* InteractionItemName = "##ViewportInteraction";
        constexpr ImGuiButtonFlags InteractionButtonFlags =
            ImGuiButtonFlags_MouseButtonLeft |
            ImGuiButtonFlags_MouseButtonRight |
            ImGuiButtonFlags_MouseButtonMiddle;

        bool IsFinitePositive(float value) noexcept
        {
            return std::isfinite(value) && value > 0.0f;
        }

        ViewportKeyState ReadKeyState(ImGuiKey key) noexcept
        {
            ViewportKeyState state;
            state.Down = ImGui::IsKeyDown(key);
            state.Pressed = ImGui::IsKeyPressed(key, false);
            state.Released = ImGui::IsKeyReleased(key);
            return state;
        }

        ViewportButtonState ReadButtonState(ImGuiMouseButton button) noexcept
        {
            ViewportButtonState state;
            state.Down = ImGui::GetIO().MouseDown[button];
            state.Pressed = ImGui::IsMouseClicked(button, false);
            state.Released = ImGui::IsMouseReleased(button);
            return state;
        }
    }

    PanelSize ViewportPanel::MeasureContent() const
    {
        if (!IsOpen())
            return {};
        ApplyPanelRedock(const_cast<ViewportPanel&>(*this));
        if (!ImGui::Begin(GetName()))
        {
            ImGui::End();
            return {};
        }
        ImVec2 available = ImGui::GetContentRegionAvail();
        available.y -= 2.0f * ImGui::GetFrameHeightWithSpacing();
        ImGui::End();
        if (!IsFinitePositive(available.x) || !IsFinitePositive(available.y))
            return {};
        return {available.x, available.y};
    }

    void ViewportPanel::ResetInteraction() noexcept
    {
        m_ImageSize = {};
        m_ImageScreenPosition = Math::Vector2{0.0f};
        m_ImageHovered = false;
        m_ImageFocused = false;
        m_ImageActive = false;
        m_PointerBaselineValid = false;
        m_LastInput = {};
    }

    void ViewportPanel::ReleaseActiveItem() noexcept
    {
        if (m_InteractionItemId != 0 && ImGui::GetActiveID() == m_InteractionItemId)
            ImGui::ClearActiveID();
    }

    void ViewportPanel::DrawToolbar(PanelContext& context)
    {
        if (context.Viewport)
        {
            const auto tool = context.Viewport->GetGizmoTool();
            if (ImGui::Button(tool == GizmoTool::Translate ? "[Translate]" : "Translate"))
                context.Viewport->SetGizmoTool(GizmoTool::Translate);
            ImGui::SetItemTooltip("Translate (W)");
            ImGui::SameLine();
            if (ImGui::Button(tool == GizmoTool::Rotate ? "[Rotate]" : "Rotate"))
                context.Viewport->SetGizmoTool(GizmoTool::Rotate);
            ImGui::SetItemTooltip("Rotate (E)");
            ImGui::SameLine();
            if (ImGui::Button(tool == GizmoTool::Scale ? "[Scale]" : "Scale"))
                context.Viewport->SetGizmoTool(GizmoTool::Scale);
            ImGui::SetItemTooltip("Scale (R)");
            ImGui::SameLine();
            const bool world = context.Viewport->GetGizmoSpace() == GizmoSpace::World;
            if (ImGui::Button(world ? "World" : "Local"))
                context.Viewport->SetGizmoSpace(world ? GizmoSpace::Local : GizmoSpace::World);
            ImGui::SetItemTooltip("Toggle transform space (X)");
            ImGui::SameLine();
            TransformSnapSettings snap = context.Viewport->GetSnapSettings();
            bool snapChanged = false;
            if (ImGui::Button(snap.Enabled ? "[Snap]" : "Snap"))
            {
                snap.Enabled = !snap.Enabled;
                snapChanged = true;
            }
            ImGui::SetItemTooltip("Toggle transform snapping");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(58.0f);
            if (ImGui::DragFloat("##SnapMove", &snap.TranslationStep, 0.05f, 0.01f, 1000.0f, "%.2f"))
                snapChanged = true;
            ImGui::SetItemTooltip("Translation snap step");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(58.0f);
            if (ImGui::DragFloat("##SnapRotate", &snap.RotationStepDegrees, 0.5f, 0.1f, 180.0f, "%.1f"))
                snapChanged = true;
            ImGui::SetItemTooltip("Rotation snap step (degrees)");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(58.0f);
            if (ImGui::DragFloat("##SnapScale", &snap.ScaleStep, 0.01f, 0.01f, 100.0f, "%.2f"))
                snapChanged = true;
            ImGui::SetItemTooltip("Scale snap step");
            if (snapChanged)
                context.Viewport->SetSnapSettings(snap);
            ImGui::SameLine();
            if (context.Owner)
            {
                const bool debugVisible = context.Owner->IsPhysicsDebugVisible();
                if (ImGui::Button(debugVisible ? "[Physics Debug]" : "Physics Debug"))
                    context.Owner->SetPhysicsDebugVisible(!debugVisible);
                ImGui::SetItemTooltip("Toggle collider wireframes in the viewport.");
                ImGui::SameLine();
                const bool previewVisible = context.Owner->IsCameraPreviewVisible();
                if (ImGui::Button(previewVisible ? "[Camera Preview]" : "Camera Preview"))
                    context.Owner->SetCameraPreviewVisible(!previewVisible);
                ImGui::SetItemTooltip("Show a picture-in-picture preview of the selected Camera3D.");
            }
            ImGui::NewLine();
            const bool perspective = context.Viewport->GetCamera().GetProjectionType() ==
                ProjectionType::Perspective;
            if (ImGui::Button(perspective ? "Perspective" : "Orthographic"))
                context.Viewport->ToggleProjectionMode();
            ImGui::SameLine();
            if (ImGui::Button("Reset View"))
            {
                context.Viewport->CancelInteraction();
                context.Viewport->GetCamera().Reset();
            }
            ImGui::SameLine();
            if (ImGui::Button("Focus Origin"))
            {
                context.Viewport->CancelInteraction();
                context.Viewport->GetCamera().Focus(Math::Vector3{0.0f}, 1.0f);
            }
            ImGui::SameLine();
            ImGui::TextUnformatted("RMB Fly | Alt+LMB Orbit | MMB Pan | Wheel Zoom");
            ImGui::SetItemTooltip("Hold RMB and use WASD / Q / E to move. Hold Shift to boost.");
        }
        else
        {
            ImGui::TextUnformatted("Viewport");
        }
    }

    void ViewportPanel::Render(PanelContext& context)
    {
        if (!IsOpen())
        {
            ReleaseActiveItem();
            ResetInteraction();
            if (context.Viewport)
                context.Viewport->CancelInteraction();
            return;
        }
        ApplyPanelRedock(*this);
        if (!ImGui::Begin(GetName()))
        {
            ReleaseActiveItem();
            ResetInteraction();
            if (context.Viewport)
                context.Viewport->CancelInteraction();
            ImGui::End();
            return;
        }
        if (ImGui::IsWindowCollapsed())
        {
            ReleaseActiveItem();
            ResetInteraction();
            if (context.Viewport)
                context.Viewport->CancelInteraction();
            ImGui::End();
            return;
        }

        DrawToolbar(context);

        const ImVec2 imagePosition = ImGui::GetCursorScreenPos();
        m_ImageScreenPosition = {imagePosition.x, imagePosition.y};
        const ImVec2 available = ImGui::GetContentRegionAvail();
        m_ImageSize = {
            IsFinitePositive(available.x) ? available.x : 0.0f,
            IsFinitePositive(available.y) ? available.y : 0.0f
        };
        const bool hasSize = m_ImageSize.Width > 0.0f && m_ImageSize.Height > 0.0f;
        const bool hasTarget = static_cast<bool>(context.ViewportImage) &&
            context.ViewportImage.Width > 0 && context.ViewportImage.Height > 0;
        if (!hasSize || !hasTarget)
        {
            ReleaseActiveItem();
            m_ImageSize = {};
            m_ImageHovered = false;
            m_ImageFocused = ImGui::IsWindowFocused();
            m_ImageActive = false;
            m_PointerBaselineValid = false;
            m_LastInput = {};
            if (context.Viewport)
                context.Viewport->CancelInteraction();
            ImGui::TextUnformatted("Scene render target unavailable.");
            ImGui::End();
            return;
        }

        const ImGuiIO& io = ImGui::GetIO();
        const auto texture = static_cast<ImTextureID>(context.ViewportImage.Texture);
        ImGui::Image(
            ImTextureRef{texture},
            ImVec2(m_ImageSize.Width, m_ImageSize.Height),
            ImVec2(0.0f, 1.0f),
            ImVec2(1.0f, 0.0f));

        // Optional editor-only picture-in-picture preview of the selected Camera3D.
        if (context.Owner && context.Owner->IsCameraPreviewVisible() && context.ActiveScene &&
            context.CameraPreviewImage && context.CameraPreviewImage.Width > 0 &&
            context.CameraPreviewImage.Height > 0)
        {
            const Entity selectedCamera = context.Owner->GetSelectedCameraEntity();
            if (selectedCamera)
            {
                const float maxPreviewWidth = std::min(260.0f, m_ImageSize.Width * 0.35f);
                const float aspect = static_cast<float>(context.CameraPreviewImage.Width) /
                    static_cast<float>(context.CameraPreviewImage.Height);
                const float previewWidth = std::max(80.0f, maxPreviewWidth);
                const float previewHeight = previewWidth / aspect;
                const float margin = 10.0f;
                const float headerHeight = ImGui::GetTextLineHeightWithSpacing() + 4.0f;
                if (previewWidth + margin * 2.0f < m_ImageSize.Width &&
                    previewHeight + headerHeight + margin * 2.0f < m_ImageSize.Height)
                {
                    const ImVec2 boxMin(
                        imagePosition.x + m_ImageSize.Width - previewWidth - margin - 6.0f,
                        imagePosition.y + m_ImageSize.Height - previewHeight - headerHeight - margin - 6.0f);
                    const ImVec2 boxMax(
                        imagePosition.x + m_ImageSize.Width - margin,
                        imagePosition.y + m_ImageSize.Height - margin);
                    ImDrawList* drawList = ImGui::GetWindowDrawList();
                    drawList->AddRectFilled(boxMin, boxMax, IM_COL32(18, 22, 30, 225), 4.0f);
                    drawList->AddRect(boxMin, boxMax, IM_COL32(95, 165, 220, 220), 4.0f, 0, 1.5f);

                    const auto& registry = context.ActiveScene->GetRegistry();
                    const auto& camComp = registry.Get<CameraComponent>(selectedCamera);
                    const std::string title = std::string(context.ActiveScene->GetName(selectedCamera)) +
                        (camComp.Primary ? " [Primary]" : "") +
                        (camComp.Orthographic ? " (Ortho)" : " (Persp)");
                    drawList->AddText(
                        ImVec2(boxMin.x + 6.0f, boxMin.y + 3.0f),
                        IM_COL32(230, 238, 248, 255),
                        title.c_str());

                    const ImVec2 imgMin(boxMin.x + 3.0f, boxMin.y + headerHeight);
                    const ImVec2 imgMax(imgMin.x + previewWidth, imgMin.y + previewHeight);
                    drawList->AddImage(
                        ImTextureRef{static_cast<ImTextureID>(context.CameraPreviewImage.Texture)},
                        imgMin, imgMax, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
                }
            }
        }

        // One stable-ID interaction item owns pointer capture over the image, including
        // drags that leave the image/window while a mouse button is held.
        ImGui::SetCursorScreenPos(imagePosition);
        ImGui::InvisibleButton(
            InteractionItemName,
            ImVec2(m_ImageSize.Width, m_ImageSize.Height),
            InteractionButtonFlags);
        if (context.Owner && ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MOFAI_ASSET_SCENE"))
            {
                if (payload->Data && payload->DataSize > 1)
                {
                    const std::string relative(static_cast<const char*>(payload->Data));
                    std::string error;
                    if (!context.Owner->InstantiateScene(relative, {}, nullptr, &error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back("Instance scene failed: " + error);
                }
            }
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MOFAI_ASSET_MATERIAL"))
            {
                if (payload->Data && payload->DataSize > 1 && context.ActiveScene &&
                    context.ActiveRenderer && context.Viewport)
                {
                    if (const auto materialId = AssetId::Parse(static_cast<const char*>(payload->Data)))
                    {
                        const ImVec2 mousePos = ImGui::GetMousePos();
                        const float localX = mousePos.x - imagePosition.x;
                        const float localY = mousePos.y - imagePosition.y;
                        const CameraRay ray = context.Viewport->GetCamera().ScreenPointToRay(localX, localY);
                        const auto candidates = BuildViewportPickCandidates(
                            *context.ActiveScene, *context.ActiveRenderer);
                        const ViewportPickHit hit = PickViewport(ray, candidates);
                        if (hit.EntityId)
                        {
                            std::string error;
                            if (!context.Owner->AssignMaterialToEntity(hit.EntityId, *materialId, &error) &&
                                context.ConsoleMessages && !error.empty())
                                context.ConsoleMessages->push_back("Assign material failed: " + error);
                            else
                                (void)context.Owner->SetSelection(hit.EntityId);
                        }
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }
        m_InteractionItemId = ImGui::GetItemID();
        const bool viewportItemHovered = ImGui::IsItemHovered();
        const bool viewportItemActive = ImGui::IsItemActive();

        const bool windowFocused = ImGui::IsWindowFocused();
        if (context.Owner && windowFocused)
            context.Owner->SetFocusedPanel(FocusedEditorPanel::Viewport);
        const bool focusLost = io.AppFocusLost;
        const bool textInputOwned = io.WantTextInput;
        const bool popupOpen = ImGui::IsPopupOpen(
            "", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        const bool otherItemActive = ImGui::IsAnyItemActive() && !viewportItemActive;
        const bool inputBlocked = !windowFocused || focusLost || textInputOwned ||
            popupOpen || otherItemActive;

        m_ImageFocused = windowFocused;
        m_ImageHovered = viewportItemHovered && !inputBlocked;
        m_ImageActive = viewportItemActive && !inputBlocked;

        ViewportInput input;
        input.Valid = true;
        input.Hovered = m_ImageHovered;
        input.Active = m_ImageActive;
        input.WindowFocused = windowFocused;
        input.FocusLost = focusLost;
        input.TextInputOwned = textInputOwned;
        input.PopupOpen = popupOpen;
        input.OtherItemActive = otherItemActive;
        input.ViewportWidth = m_ImageSize.Width;
        input.ViewportHeight = m_ImageSize.Height;
        input.PixelWidth = context.ViewportImage.Width;
        input.PixelHeight = context.ViewportImage.Height;
        input.DeltaSeconds = std::isfinite(context.DeltaSeconds) && context.DeltaSeconds > 0.0f
            ? context.DeltaSeconds
            : 0.0f;

        const bool viewportWasInteracting = context.Viewport &&
            (context.Viewport->IsInteracting() || context.Viewport->IsPicking());
        const bool viewportHasInputFocus = !inputBlocked &&
            (viewportItemHovered || viewportItemActive || viewportWasInteracting);
        input.AltDown = viewportHasInputFocus && io.KeyAlt;
        const bool pointerAvailable = ImGui::IsMousePosValid(&io.MousePos);
        const bool canTrackPointer = viewportHasInputFocus && pointerAvailable;
        if (!canTrackPointer)
        {
            m_PointerBaselineValid = false;
        }
        else
        {
            if (!m_PointerBaselineValid)
            {
                // First usable frame after reactivation: establish a fresh baseline and
                // ignore any stale pointer delta or wheel from the inactive period.
                m_LastPointerScreen = {io.MousePos.x, io.MousePos.y};
                m_PointerBaselineValid = true;
                input.PointerDelta = {0.0f, 0.0f};
                input.WheelDelta = 0.0f;
            }
            else
            {
                input.PointerDelta = {
                    io.MousePos.x - m_LastPointerScreen.x,
                    io.MousePos.y - m_LastPointerScreen.y
                };
                input.WheelDelta = io.MouseWheel;
                m_LastPointerScreen = {io.MousePos.x, io.MousePos.y};
            }
            input.PointerPosition = {
                io.MousePos.x - imagePosition.x,
                io.MousePos.y - imagePosition.y
            };
        }

        if (viewportHasInputFocus)
        {
            input.Left = ReadButtonState(ImGuiMouseButton_Left);
            input.Middle = ReadButtonState(ImGuiMouseButton_Middle);
            input.Right = ReadButtonState(ImGuiMouseButton_Right);
            input.MoveForward = ReadKeyState(ImGuiKey_W);
            input.MoveBackward = ReadKeyState(ImGuiKey_S);
            input.MoveLeft = ReadKeyState(ImGuiKey_A);
            input.MoveRight = ReadKeyState(ImGuiKey_D);
            input.MoveUp = ReadKeyState(ImGuiKey_E);
            input.MoveDown = ReadKeyState(ImGuiKey_Q);
            input.Boost.Down = io.KeyShift;
            input.Boost.Pressed = ImGui::IsKeyPressed(ImGuiKey_LeftShift, false) ||
                ImGui::IsKeyPressed(ImGuiKey_RightShift, false);
            input.Boost.Released = ImGui::IsKeyReleased(ImGuiKey_LeftShift) ||
                ImGui::IsKeyReleased(ImGuiKey_RightShift);
            input.Escape = ReadKeyState(ImGuiKey_Escape);
        }
        input.AdditiveSelection = viewportHasInputFocus && (io.KeyCtrl || io.KeyShift);
        if (windowFocused && !inputBlocked && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper && !io.KeyShift)
        {
            input.TranslateToolPressed = ImGui::IsKeyPressed(ImGuiKey_W, false);
            input.RotateToolPressed = ImGui::IsKeyPressed(ImGuiKey_E, false);
            input.ScaleToolPressed = ImGui::IsKeyPressed(ImGuiKey_R, false);
            input.ToggleSpacePressed = ImGui::IsKeyPressed(ImGuiKey_X, false);
        }

        m_LastInput = input;
        if (context.Viewport)
        {
            if (context.SelectedEntities && context.Selection)
            {
                context.Viewport->Update(
                    input,
                    context.ActiveScene,
                    context.SelectedEntities,
                    context.Selection,
                    context.ActiveRenderer);
            }
            else
            {
                context.Viewport->Update(
                    input,
                    context.ActiveScene,
                    context.Selection,
                    context.ActiveRenderer);
            }
            if (inputBlocked || context.Viewport->WasEscapeConsumed())
            {
                ReleaseActiveItem();
                m_ImageActive = false;
                if (context.Viewport->WasEscapeConsumed())
                    m_PointerBaselineValid = false;
            }
        }
        ImGui::End();
    }
}
