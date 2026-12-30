#pragma once

#include "AssetIconCache.h"
#include "EditorPanel.h"

#include <ECS/ECS.h>
#include <Math/Math.h>
#include <Resources/MaterialFile.h>
#include <Runtime/RuntimeComponents.h>

#include <filesystem>
#include <string>
#include <vector>

namespace Mofai::Editor
{
    class InspectorPanel final : public EditorPanel
    {
    public:
        InspectorPanel() : EditorPanel("Inspector") {}
        ~InspectorPanel() override;
        void Render(PanelContext& context) override;
        // Must be called before the borrowed Renderer/OpenGL context is destroyed.
        void ReleaseGraphicsResources(Renderer& renderer) noexcept;
        // Forget resources without touching GL; used only after the context is already gone.
        void ReleaseGraphicsResources() noexcept;

    private:
        // Cached Euler angles let the rotation be edited in degrees while the Transform stores a quaternion.
        // The cache is resynchronized whenever the transform changes outside Properties (e.g. gizmo drags).
        void SyncRotationCache(Entity entity, const Math::Quaternion& rotation);
        void DrawMultiSelection(PanelContext& context, const std::vector<Entity>& selected);
        void DrawRenderableInspector(PanelContext& context, Entity entity);
        void LoadMaterialEditor(const AssetRegistry& registry, const AssetId& materialAsset);
        void DrawMaterialEditor(PanelContext& context, Entity entity, RenderableComponent& renderable);
        void DrawMaterialPreview(PanelContext& context, const std::filesystem::path& materialRelativePath);

        Entity m_RotationEntity;
        Math::Vector3 m_RotationEulerDegrees{};

        AssetId m_MaterialEditorAsset;
        MaterialFileData m_MaterialEditorData;
        std::filesystem::path m_MaterialEditorSourcePath;
        bool m_MaterialEditorLoaded = false;
        bool m_MaterialEditorDirty = false;
        bool m_MaterialEditorErrorReported = false;
        bool m_AllowEditSharedDefault = false;
        std::string m_MaterialEditorError;
        AssetIconCache m_PreviewIcons;
        char m_NewMaterialPath[160] = "Material.artmat";
        char m_SearchFilter[128]{};
        bool m_Locked = false;
        Entity m_LockedEntity;
        bool m_RequestNewMaterialPopup = false;
    };
}
