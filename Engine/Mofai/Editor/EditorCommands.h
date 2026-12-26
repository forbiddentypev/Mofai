#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Mofai::Editor
{
    struct EditorCommand
    {
        std::string Id;
        std::string Label;
        std::string Shortcut;
        std::string Category;
        std::function<bool()> IsEnabled;
        std::function<void()> Execute;
    };

    // Centralized command registry used by menus, toolbars, and keyboard shortcuts.
    class EditorCommandRegistry
    {
    public:
        void Register(EditorCommand command);
        void Clear() noexcept;

        [[nodiscard]] const EditorCommand* Find(std::string_view id) const noexcept;
        [[nodiscard]] bool CanExecute(std::string_view id) const;
        [[nodiscard]] bool Execute(std::string_view id) const;
        [[nodiscard]] const std::vector<EditorCommand>& GetAll() const noexcept { return m_Commands; }
        [[nodiscard]] std::vector<const EditorCommand*> GetByCategory(std::string_view category) const;

    private:
        std::vector<EditorCommand> m_Commands;
    };
}
