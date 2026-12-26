#include "UICanvas.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace Mofai::UI
{
    namespace
    {
        std::string_view TypeKey(UIWidgetType type) noexcept
        {
            switch (type)
            {
                case UIWidgetType::Text: return "text";
                case UIWidgetType::Button: return "button";
                case UIWidgetType::Image: return "image";
                case UIWidgetType::Slider: return "slider";
                case UIWidgetType::ProgressBar: return "progress";
                default: return "panel";
            }
        }

        UIWidgetType ParseTypeKey(std::string_view key) noexcept
        {
            if (key == "text") return UIWidgetType::Text;
            if (key == "button") return UIWidgetType::Button;
            if (key == "image") return UIWidgetType::Image;
            if (key == "slider") return UIWidgetType::Slider;
            if (key == "progress") return UIWidgetType::ProgressBar;
            return UIWidgetType::Panel;
        }

        std::string Clean(std::string s)
        {
            for (char& ch : s)
            {
                if (ch == '\n' || ch == '\r' || ch == '|')
                    ch = ' ';
            }
            return s;
        }

        std::vector<std::string> SplitPipe(std::string_view line)
        {
            std::vector<std::string> out;
            std::size_t start = 0;
            while (start <= line.size())
            {
                const std::size_t sep = line.find('|', start);
                if (sep == std::string_view::npos)
                {
                    out.emplace_back(line.substr(start));
                    break;
                }
                out.emplace_back(line.substr(start, sep - start));
                start = sep + 1;
            }
            return out;
        }
    }

    const char* GetUIWidgetTypeName(UIWidgetType type) noexcept
    {
        switch (type)
        {
            case UIWidgetType::Text: return "Text";
            case UIWidgetType::Button: return "Button";
            case UIWidgetType::Image: return "Image";
            case UIWidgetType::Slider: return "Slider";
            case UIWidgetType::ProgressBar: return "Progress Bar";
            default: return "Panel";
        }
    }

    UIWidget& UICanvas::AddWidget(UIWidgetType type, std::string name)
    {
        UIWidget widget;
        widget.Id = m_NextId++;
        widget.Type = type;
        widget.Name = name.empty() ? std::string{GetUIWidgetTypeName(type)} + "_" + std::to_string(widget.Id) : std::move(name);
        widget.Position = {40.0f + static_cast<float>((widget.Id - 1) % 6) * 28.0f,
                           40.0f + static_cast<float>((widget.Id - 1) % 6) * 24.0f};
        switch (type)
        {
            case UIWidgetType::Panel: widget.Size = {260.0f, 140.0f}; widget.Color = {0.13f, 0.15f, 0.19f, 0.90f}; break;
            case UIWidgetType::Text: widget.Size = {180.0f, 32.0f}; widget.Text = "Text Label"; widget.Color = {0.0f, 0.0f, 0.0f, 0.0f}; break;
            case UIWidgetType::Button: widget.Size = {160.0f, 42.0f}; widget.Text = "Button"; widget.Color = {0.95f, 0.51f, 0.12f, 1.0f}; break;
            case UIWidgetType::Image: widget.Size = {128.0f, 128.0f}; widget.Color = {0.85f, 0.85f, 0.85f, 1.0f}; break;
            case UIWidgetType::Slider: widget.Size = {220.0f, 28.0f}; widget.Value = 0.5f; break;
            case UIWidgetType::ProgressBar: widget.Size = {240.0f, 24.0f}; widget.Value = 0.65f; widget.Color = {0.95f, 0.51f, 0.12f, 1.0f}; break;
        }
        Widgets.push_back(std::move(widget));
        return Widgets.back();
    }

    bool UICanvas::RemoveWidget(std::uint64_t id)
    {
        auto it = std::find_if(Widgets.begin(), Widgets.end(),
            [&](const UIWidget& w) { return w.Id == id; });
        if (it == Widgets.end())
            return false;
        Widgets.erase(it);
        return true;
    }

    UIWidget* UICanvas::FindWidget(std::uint64_t id) noexcept
    {
        auto it = std::find_if(Widgets.begin(), Widgets.end(),
            [&](const UIWidget& w) { return w.Id == id; });
        return it == Widgets.end() ? nullptr : &(*it);
    }

    const UIWidget* UICanvas::FindWidget(std::uint64_t id) const noexcept
    {
        auto it = std::find_if(Widgets.begin(), Widgets.end(),
            [&](const UIWidget& w) { return w.Id == id; });
        return it == Widgets.end() ? nullptr : &(*it);
    }

    std::string UICanvas::Serialize() const
    {
        std::ostringstream out;
        out << std::setprecision(7);
        out << "mofai_ui 1\n";
        out << "name|" << Clean(Name) << '\n';
        out << "size|" << ReferenceSize.x << '|' << ReferenceSize.y << '\n';
        for (const UIWidget& w : Widgets)
        {
            out << "widget|" << w.Id << '|' << TypeKey(w.Type) << '|' << Clean(w.Name) << '|'
                << w.Position.x << '|' << w.Position.y << '|' << w.Size.x << '|' << w.Size.y << '|'
                << w.Color.x << '|' << w.Color.y << '|' << w.Color.z << '|' << w.Color.w << '|'
                << w.TextColor.x << '|' << w.TextColor.y << '|' << w.TextColor.z << '|' << w.TextColor.w << '|'
                << Clean(w.Text) << '|' << Clean(w.TexturePath) << '|' << w.Value << '|'
                << (w.Visible ? 1 : 0) << '\n';
        }
        return out.str();
    }

    bool UICanvas::Deserialize(std::string_view text, std::string* error)
    {
        if (error)
            error->clear();
        UICanvas parsed;
        bool sawHeader = false;
        std::size_t start = 0;
        while (start <= text.size())
        {
            const std::size_t end = text.find('\n', start);
            std::string line{text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start)};
            start = end == std::string_view::npos ? text.size() + 1 : end + 1;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty())
                continue;
            if (!sawHeader)
            {
                if (line != "mofai_ui 1")
                {
                    if (error) *error = "Unsupported or invalid UI canvas header.";
                    return false;
                }
                sawHeader = true;
                continue;
            }
            const auto parts = SplitPipe(line);
            try
            {
                if (parts[0] == "name" && parts.size() >= 2)
                    parsed.Name = parts[1];
                else if (parts[0] == "size" && parts.size() >= 3)
                    parsed.ReferenceSize = {std::stof(parts[1]), std::stof(parts[2])};
                else if (parts[0] == "widget" && parts.size() >= 20)
                {
                    UIWidget w;
                    w.Id = std::stoull(parts[1]);
                    w.Type = ParseTypeKey(parts[2]);
                    w.Name = parts[3];
                    w.Position = {std::stof(parts[4]), std::stof(parts[5])};
                    w.Size = {std::max(1.0f, std::stof(parts[6])), std::max(1.0f, std::stof(parts[7]))};
                    w.Color = {std::stof(parts[8]), std::stof(parts[9]), std::stof(parts[10]), std::stof(parts[11])};
                    w.TextColor = {std::stof(parts[12]), std::stof(parts[13]), std::stof(parts[14]), std::stof(parts[15])};
                    w.Text = parts[16];
                    w.TexturePath = parts[17];
                    w.Value = std::clamp(std::stof(parts[18]), 0.0f, 1.0f);
                    w.Visible = parts[19] == "1";
                    if (w.Id >= parsed.m_NextId)
                        parsed.m_NextId = w.Id + 1;
                    parsed.Widgets.push_back(std::move(w));
                }
            }
            catch (const std::exception& ex)
            {
                if (error) *error = std::string{"Malformed UI canvas entry: "} + ex.what();
                return false;
            }
        }
        if (!sawHeader)
        {
            if (error) *error = "UI canvas file is empty.";
            return false;
        }
        *this = std::move(parsed);
        return true;
    }

    bool UICanvas::SaveToFile(const std::filesystem::path& path, std::string* error) const
    {
        std::error_code ec;
        if (!path.parent_path().empty())
            std::filesystem::create_directories(path.parent_path(), ec);
        if (ec)
        {
            if (error) *error = ec.message();
            return false;
        }
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out)
        {
            if (error) *error = "Could not open UI canvas for writing: " + path.string();
            return false;
        }
        const std::string data = Serialize();
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        if (!out.good())
        {
            if (error) *error = "Failed writing UI canvas: " + path.string();
            return false;
        }
        return true;
    }

    bool UICanvas::LoadFromFile(const std::filesystem::path& path, std::string* error)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
        {
            if (error) *error = "Could not open UI canvas file: " + path.string();
            return false;
        }
        std::ostringstream ss;
        ss << in.rdbuf();
        return Deserialize(ss.str(), error);
    }
}
