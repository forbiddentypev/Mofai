#pragma once

#include "EditorPanel.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace Mofai::Editor
{
    struct SourceDocument
    {
        std::filesystem::path Path;
        std::string Text;
        std::vector<char> EditBuffer;
        std::string DiskText;
        bool Unsaved = false;
        bool PlainText = false;
        bool HasUtf8Bom = false;
        std::string Warning;
        std::string ExternalWarning;
        bool CloseConfirmPending = false;
        bool FocusRequested = false;
        bool NeedsInitialDock = true;
        int CursorLine = 1;
        int CursorColumn = 1;
        int CursorByteOffset = 0;
        int PendingGotoLine = 0;
        int PendingGotoColumn = 1;
        int GoToLineInput = 1;
        std::filesystem::file_time_type ObservedWriteTime{};
        std::uintmax_t ObservedFileSize = 0;
    };

    class CodeEditorPanel final : public EditorPanel
    {
    public:
        CodeEditorPanel();

        [[nodiscard]] static bool IsSupportedSourcePath(const std::filesystem::path& path) noexcept;
        [[nodiscard]] static bool IsSupportedTextPath(const std::filesystem::path& path) noexcept;
        [[nodiscard]] static bool IsSupportedDocumentPath(const std::filesystem::path& path) noexcept;
        [[nodiscard]] bool OpenSource(std::filesystem::path path, std::string* error = nullptr);
        [[nodiscard]] bool OpenAtLocation(
            std::filesystem::path path,
            int line,
            int column = 1,
            std::string* error = nullptr);
        [[nodiscard]] SourceDocument* GetDocument(const std::filesystem::path& path) noexcept;
        [[nodiscard]] const SourceDocument* GetDocument(const std::filesystem::path& path) const noexcept;
        [[nodiscard]] const std::filesystem::path& GetActivePath() const noexcept { return m_ActiveDocumentPath; }
        [[nodiscard]] bool SaveDocument(const std::filesystem::path& path, std::string* error = nullptr);
        [[nodiscard]] bool SaveActive(std::string* error = nullptr);
        // Updates an open document's path/key after a project asset rename or move; preserves unsaved edits.
        [[nodiscard]] bool HandlePathMoved(
            const std::filesystem::path& oldPath,
            const std::filesystem::path& newPath,
            std::string* error = nullptr);
        // Detects files rewritten, removed, or replaced on disk while open and sets ExternalWarning.
        [[nodiscard]] bool RefreshExternalChanges();
        [[nodiscard]] bool ReloadDocument(const std::filesystem::path& path, std::string* error = nullptr);
        [[nodiscard]] bool CloseDocument(
            const std::filesystem::path& path,
            bool forceDiscard = false,
            std::string* error = nullptr);
        [[nodiscard]] bool CloseActive(std::string* error = nullptr);
        [[nodiscard]] std::size_t GetOpenDocumentCount() const noexcept { return m_Documents.size(); }

        void SetDefaultDockId(unsigned int dockId) noexcept { m_DefaultDockId = dockId; }
        // Forces open document windows back into the current default dock on the next render.
        void QueueDocumentRedock() noexcept { m_RedockDocuments = true; }
        void Render(PanelContext& context) override;

    private:
        void RenderDocumentWindow(
            const std::string& key,
            SourceDocument& document,
            PanelContext& context,
            std::vector<std::string>& closedKeys);

        std::map<std::string, SourceDocument> m_Documents;
        std::string m_ActiveKey;
        std::filesystem::path m_ActiveDocumentPath;
        unsigned int m_DefaultDockId = 0;
        bool m_RedockDocuments = false;
    };
}
