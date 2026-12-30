#include "ViewportPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorTheme.h"
#include "ViewportPicking.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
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
        available.y -= ImGui::GetFrameHeightWithSpacing();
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
        if (!context.Viewport)
        {
            ImGui::TextUnformatted("Viewport");
            return;
        }

        auto drawSep = []() {
            ImGui::SameLine(0.0f, 4.0f);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddLine(
                ImVec2(p.x, p.y + 3.0f), ImVec2(p.x, p.y + 19.0f),
                ColorU32FromHex(EditorColors::BorderStrong));
            ImGui::Dummy(ImVec2(1.0f, 22.0f));
            ImGui::SameLine(0.0f, 4.0f);
        };

        if (context.Owner)
        {
            const auto mode = context.Owner->GetViewportRenderMode();
            const char* modeLabel = mode == ViewportRenderMode::Lit ? "Lit"
                : (mode == ViewportRenderMode::Unlit ? "Unlit" : "Wireframe");
            if (IconLabelButton("##vp_mode", UiIcon::Light, modeLabel,
                    mode != ViewportRenderMode::Lit, true, false, 22.0f, "Viewport Render Mode",
                    ColorU32FromHex(EditorColors::AccentOrange)))
                ImGui::OpenPopup("##vp_mode_popup");
            if (ImGui::BeginPopup("##vp_mode_popup"))
            {
                if (ImGui::MenuItem("Lit", nullptr, mode == ViewportRenderMode::Lit))
                    context.Owner->SetViewportRenderMode(ViewportRenderMode::Lit);
                if (ImGui::MenuItem("Unlit", nullptr, mode == ViewportRenderMode::Unlit))
                    context.Owner->SetViewportRenderMode(ViewportRenderMode::Unlit);
                if (ImGui::MenuItem("Wireframe", nullptr, mode == ViewportRenderMode::Wireframe))
                    context.Owner->SetViewportRenderMode(ViewportRenderMode::Wireframe);
                ImGui::EndPopup();
            }

            drawSep();

            const bool shadows = context.Owner->AreViewportShadowsEnabled();
            if (IconLabelButton("##vp_shadows", UiIcon::Cube, "Shadows",
                    shadows, true, false, 22.0f, "Toggle Viewport Shadows"))
                context.Owner->SetViewportShadowsEnabled(!shadows);

            ImGui::SameLine(0.0f, 3.0f);
            const bool grid = context.Owner->IsViewportGridVisible();
            if (IconLabelButton("##vp_grid", UiIcon::Grid, "Grid",
                    grid, true, false, 22.0f, "Toggle Viewport Grid"))
                context.Owner->SetViewportGridVisible(!grid);

            ImGui::SameLine(0.0f, 3.0f);
            const bool sky = context.Owner->IsViewportSkyVisible();
            if (IconLabelButton("##vp_sky", UiIcon::Sky, "Sky",
                    sky, true, false, 22.0f, "Toggle Viewport Sky"))
                context.Owner->SetViewportSkyVisible(!sky);

            drawSep();

            float fov = context.Owner->GetViewportFovDegrees();
            ImGui::SetNextItemWidth(74.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 3.0f));
            if (ImGui::DragFloat("##vp_fov", &fov, 0.25f, 15.0f, 120.0f, "FOV: %.0f"))
                context.Owner->SetViewportFovDegrees(fov);
            ImGui::PopStyleVar();
            ImGui::SetItemTooltip("Camera vertical field of view (degrees)");
        }

        ImGui::SameLine(0.0f, 4.0f);
        const bool perspective = context.Viewport->GetCamera().GetProjectionType() ==
            ProjectionType::Perspective;
        if (IconLabelButton("##vp_proj", UiIcon::Camera, perspective ? "Perspective" : "Orthographic",
                false, true, false, 22.0f, "Camera Projection Mode"))
            context.Viewport->ToggleProjectionMode();

        drawSep();

        if (IconLabelButton("##vp_reset", UiIcon::Reset, "Reset View",
                false, false, false, 22.0f, "Restore Default Camera View"))
        {
            context.Viewport->CancelInteraction();
            context.Viewport->GetCamera().Reset();
        }
        ImGui::SameLine(0.0f, 3.0f);
        if (IconLabelButton("##vp_focus", UiIcon::Target, "Focus Origin",
                false, false, false, 22.0f, "Focus Camera on World Origin"))
        {
            context.Viewport->CancelInteraction();
            context.Viewport->GetCamera().Focus(Math::Vector3{0.0f}, 1.0f);
        }

        if (context.Owner)
        {
            const float maxBtnW = 24.0f;
            const float avail = ImGui::GetContentRegionAvail().x;
            if (avail > maxBtnW + 4.0f)
                ImGui::SameLine(ImGui::GetCursorPosX() + avail - maxBtnW);
            else
                ImGui::SameLine(0.0f, 4.0f);
            const bool maximized = context.Owner->IsViewportMaximized();
            if (IconButton("##vp_maximize", UiIcon::Maximize, ImVec2(22.0f, 22.0f),
                    maximized, maximized ? "Restore Viewport Layout" : "Maximize Viewport"))
                context.Owner->ToggleViewportMaximize();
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
        const bool maximized = context.Owner && context.Owner->IsViewportMaximized();
        if (maximized)
        {
            if (const ImGuiViewport* mainVp = ImGui::GetMainViewport())
            {
                const float topOffset = EditorMetrics::MenuBarHeight + EditorMetrics::ToolbarHeight +
                    EditorMetrics::SceneTabHeight;
                const float bottomOffset = EditorMetrics::BottomTabBarHeight + EditorMetrics::StatusBarHeight;
                ImGui::SetNextWindowPos(ImVec2(mainVp->Pos.x, mainVp->Pos.y + topOffset), ImGuiCond_Always);
                ImGui::SetNextWindowSize(
                    ImVec2(mainVp->Size.x, std::max(64.0f, mainVp->Size.y - topOffset - bottomOffset)),
                    ImGuiCond_Always);
            }
        }
        else
        {
            ApplyPanelRedock(*this);
        }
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

        // Live world-axis orientation indicator in the upper-right corner matching Agent/NewEditor.webp.
        if (context.Viewport && m_ImageSize.Width > 96.0f && m_ImageSize.Height > 96.0f)
        {
            const Math::Matrix4& view = context.Viewport->GetCamera().GetViewMatrix();
            const ImVec2 gizmoCenter(
                imagePosition.x + m_ImageSize.Width - 44.0f,
                imagePosition.y + 44.0f);
            constexpr float axisLen = 24.0f;
            constexpr float nodeRadius = 8.0f;
            struct AxisEntry
            {
                const char* Label;
                Math::Vector3 Dir;
                ImU32 Color;
            };
            std::array<AxisEntry, 3> axes{{
                {"X", Math::Vector3(view[0][0], view[1][0], view[2][0]), ColorU32FromHex(EditorColors::AxisX)},
                {"Y", Math::Vector3(view[0][1], view[1][1], view[2][1]), ColorU32FromHex(EditorColors::AxisY)},
                {"Z", Math::Vector3(view[0][2], view[1][2], view[2][2]), ColorU32FromHex(EditorColors::AxisZ)}
            }};
            // Back-to-front draw order by camera-space Z (more negative is farther).
            std::sort(axes.begin(), axes.end(), [](const AxisEntry& a, const AxisEntry& b) {
                return a.Dir.z < b.Dir.z;
            });
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddCircleFilled(gizmoCenter, 34.0f, ColorU32FromHex(EditorColors::BackgroundBase, 0.42f), 24);
            for (const AxisEntry& axis : axes)
            {
                const ImVec2 tip(
                    gizmoCenter.x + axis.Dir.x * axisLen,
                    gizmoCenter.y - axis.Dir.y * axisLen);
                dl->AddLine(gizmoCenter, tip, axis.Color, 2.0f);
                dl->AddCircleFilled(tip, nodeRadius, axis.Color, 16);
                const ImVec2 ts = ImGui::CalcTextSize(axis.Label);
                dl->AddText(ImVec2(tip.x - ts.x * 0.5f, tip.y - ts.y * 0.5f),
                    ColorU32FromHex(EditorColors::TextPrimary), axis.Label);
            }
            dl->AddCircleFilled(gizmoCenter, 3.0f, ColorU32FromHex(EditorColors::TextPrimary), 12);
        }

        // Bottom-left navigation hint pill matching Agent/NewEditor.webp.
        if (m_ImageSize.Width > 260.0f && m_ImageSize.Height > 48.0f)
        {
            constexpr const char* hint = "RMB: Fly  |  Alt + LMB: Orbit  |  MMB: Pan  |  Wheel: Zoom";
            const ImVec2 hintSize = ImGui::CalcTextSize(hint);
            const ImVec2 pillMin(
                imagePosition.x + 10.0f,
                imagePosition.y + m_ImageSize.Height - hintSize.y - 16.0f);
            const ImVec2 pillMax(
                pillMin.x + hintSize.x + 16.0f,
                pillMin.y + hintSize.y + 8.0f);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(pillMin, pillMax, ColorU32FromHex(EditorColors::BackgroundBase, 0.78f), 4.0f);
            dl->AddRect(pillMin, pillMax, ColorU32FromHex(EditorColors::Border, 0.85f), 4.0f);
            dl->AddText(ImVec2(pillMin.x + 8.0f, pillMin.y + 4.0f),
                ColorU32FromHex(EditorColors::TextSecondary), hint);
        }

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
