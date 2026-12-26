#pragma once

#include <Math/Math.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Mofai::UI
{
    enum class UIWidgetType : std::uint8_t
    {
        Panel,
        Text,
        Button,
        Image,
        Slider,
        ProgressBar
    };

    struct UIWidget
    {
        std::uint64_t Id = 0;
        std::string Name = "Widget";
        UIWidgetType Type = UIWidgetType::Panel;
        Math::Vector2 Position{20.0f, 20.0f};
        Math::Vector2 Size{160.0f, 40.0f};
        Math::Vector4 Color{0.20f, 0.22f, 0.27f, 0.92f};
        Math::Vector4 TextColor{0.93f, 0.94f, 0.96f, 1.0f};
        std::string Text = "Label";
        std::string TexturePath;
        float Value = 0.5f;
        bool Visible = true;
    };

    // Runtime-serializable visual UI canvas document (.mofaiui format, version 1).
    class UICanvas
    {
    public:
        std::string Name = "HUD";
        Math::Vector2 ReferenceSize{1280.0f, 720.0f};
        std::vector<UIWidget> Widgets;

        UIWidget& AddWidget(UIWidgetType type, std::string name = {});
        bool RemoveWidget(std::uint64_t id);
        [[nodiscard]] UIWidget* FindWidget(std::uint64_t id) noexcept;
        [[nodiscard]] const UIWidget* FindWidget(std::uint64_t id) const noexcept;

        [[nodiscard]] std::string Serialize() const;
        [[nodiscard]] bool Deserialize(std::string_view text, std::string* error = nullptr);
        [[nodiscard]] bool SaveToFile(const std::filesystem::path& path, std::string* error = nullptr) const;
        [[nodiscard]] bool LoadFromFile(const std::filesystem::path& path, std::string* error = nullptr);

    private:
        std::uint64_t m_NextId = 1;
    };

    [[nodiscard]] const char* GetUIWidgetTypeName(UIWidgetType type) noexcept;
}
