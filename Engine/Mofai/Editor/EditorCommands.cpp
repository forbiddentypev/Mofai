#include "EditorCommands.h"

#include <algorithm>

namespace Mofai::Editor
{
    void EditorCommandRegistry::Register(EditorCommand command)
    {
        if (command.Id.empty())
            return;
        auto it = std::find_if(m_Commands.begin(), m_Commands.end(),
            [&](const EditorCommand& existing) { return existing.Id == command.Id; });
        if (it != m_Commands.end())
            *it = std::move(command);
        else
            m_Commands.push_back(std::move(command));
    }

    void EditorCommandRegistry::Clear() noexcept
    {
        m_Commands.clear();
    }

    const EditorCommand* EditorCommandRegistry::Find(std::string_view id) const noexcept
    {
        auto it = std::find_if(m_Commands.begin(), m_Commands.end(),
            [&](const EditorCommand& command) { return command.Id == id; });
        return it == m_Commands.end() ? nullptr : &(*it);
    }

    bool EditorCommandRegistry::CanExecute(std::string_view id) const
    {
        const EditorCommand* command = Find(id);
        if (!command || !command->Execute)
            return false;
        return !command->IsEnabled || command->IsEnabled();
    }

    bool EditorCommandRegistry::Execute(std::string_view id) const
    {
        const EditorCommand* command = Find(id);
        if (!command || !command->Execute)
            return false;
        if (command->IsEnabled && !command->IsEnabled())
            return false;
        command->Execute();
        return true;
    }

    std::vector<const EditorCommand*> EditorCommandRegistry::GetByCategory(std::string_view category) const
    {
        std::vector<const EditorCommand*> result;
        for (const EditorCommand& command : m_Commands)
        {
            if (command.Category == category)
                result.push_back(&command);
        }
        return result;
    }
}
