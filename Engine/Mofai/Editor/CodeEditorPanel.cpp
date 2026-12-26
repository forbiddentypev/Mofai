#include "CodeEditorPanel.h"
#include "Editor.h"
#include "EditorDock.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <string_view>
#include <system_error>
#include <unordered_set>

namespace Mofai::Editor
{
    namespace
    {
        bool ReadText(const std::filesystem::path& path, std::string& outText, std::string* error)
        {
            std::error_code fsError;
            if (!std::filesystem::is_regular_file(path, fsError) || fsError)
            {
                if (error)
                    *error = "Source file does not exist: " + path.string();
                return false;
            }
            std::ifstream stream(path, std::ios::binary);
            if (!stream)
            {
                if (error)
                    *error = "Could not open source file: " + path.string();
                return false;
            }
            outText.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
            if (stream.bad())
            {
                if (error)
                    *error = "Failed while reading source file: " + path.string();
                return false;
            }
            return true;
        }

        bool WriteText(const std::filesystem::path& path, const std::string& text, std::string* error)
        {
            std::ofstream stream(path, std::ios::binary | std::ios::trunc);
            if (!stream)
            {
                if (error)
                    *error = "Could not save source file: " + path.string();
                return false;
            }
            stream.write(text.data(), static_cast<std::streamsize>(text.size()));
            if (!stream)
            {
                if (error)
                    *error = "Could not finish saving source file: " + path.string();
                return false;
            }
            return true;
        }

        bool ReadFileStamp(
            const std::filesystem::path& path,
            std::filesystem::file_time_type& outWriteTime,
            std::uintmax_t& outSize)
        {
            std::error_code fsError;
            if (!std::filesystem::is_regular_file(path, fsError) || fsError)
                return false;
            const auto writeTime = std::filesystem::last_write_time(path, fsError);
            if (fsError)
                return false;
            const auto size = std::filesystem::file_size(path, fsError);
            if (fsError)
                return false;
            outWriteTime = writeTime;
            outSize = size;
            return true;
        }

        bool IsSourceExtension(const std::filesystem::path& path)
        {
            std::string extension = path.extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char ch) {
                return static_cast<char>(std::tolower(ch));
            });
            return extension == ".cpp" || extension == ".cxx" || extension == ".cc" ||
                extension == ".c" || extension == ".h" || extension == ".hpp" ||
                extension == ".hh" || extension == ".inl";
        }

        bool IsTextExtension(const std::filesystem::path& path)
        {
            std::string extension = path.extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char ch) {
                return static_cast<char>(std::tolower(ch));
            });
            return extension == ".txt";
        }

        bool IsValidUtf8Text(std::string_view text, bool& outHasBom, std::string& outError) noexcept
        {
            outHasBom = text.size() >= 3 &&
                static_cast<unsigned char>(text[0]) == 0xEFu &&
                static_cast<unsigned char>(text[1]) == 0xBBu &&
                static_cast<unsigned char>(text[2]) == 0xBFu;
            const unsigned char* bytes = reinterpret_cast<const unsigned char*>(text.data());
            const std::size_t size = text.size();
            std::size_t i = outHasBom ? 3 : 0;
            while (i < size)
            {
                const unsigned char b = bytes[i];
                if (b == 0)
                {
                    outError = "File contains binary null bytes and cannot be safely edited as text.";
                    return false;
                }
                if (b <= 0x7Fu)
                {
                    ++i;
                    continue;
                }
                if ((b & 0xE0u) == 0xC0u)
                {
                    if (i + 1 >= size || (bytes[i + 1] & 0xC0u) != 0x80u || b < 0xC2u)
                    {
                        outError = "File contains invalid UTF-8 byte sequence.";
                        return false;
                    }
                    i += 2;
                    continue;
                }
                if ((b & 0xF0u) == 0xE0u)
                {
                    if (i + 2 >= size || (bytes[i + 1] & 0xC0u) != 0x80u ||
                        (bytes[i + 2] & 0xC0u) != 0x80u)
                    {
                        outError = "File contains invalid UTF-8 byte sequence.";
                        return false;
                    }
                    const unsigned int cp = ((b & 0x0Fu) << 12) |
                        ((bytes[i + 1] & 0x3Fu) << 6) | (bytes[i + 2] & 0x3Fu);
                    if (cp < 0x800u || (cp >= 0xD800u && cp <= 0xDFFFu))
                    {
                        outError = "File contains invalid UTF-8 code point.";
                        return false;
                    }
                    i += 3;
                    continue;
                }
                if ((b & 0xF8u) == 0xF0u)
                {
                    if (i + 3 >= size || (bytes[i + 1] & 0xC0u) != 0x80u ||
                        (bytes[i + 2] & 0xC0u) != 0x80u || (bytes[i + 3] & 0xC0u) != 0x80u)
                    {
                        outError = "File contains invalid UTF-8 byte sequence.";
                        return false;
                    }
                    const unsigned int cp = ((b & 0x07u) << 18) |
                        ((bytes[i + 1] & 0x3Fu) << 12) | ((bytes[i + 2] & 0x3Fu) << 6) |
                        (bytes[i + 3] & 0x3Fu);
                    if (cp < 0x10000u || cp > 0x10FFFFu)
                    {
                        outError = "File contains invalid UTF-8 code point.";
                        return false;
                    }
                    i += 4;
                    continue;
                }
                outError = "File contains invalid UTF-8 byte sequence.";
                return false;
            }
            return true;
        }

        std::string NormalizeKey(const std::filesystem::path& path)
        {
            std::error_code fsError;
            const auto canonical = std::filesystem::weakly_canonical(path, fsError);
            if (!fsError)
                return canonical.lexically_normal().generic_string();
            return std::filesystem::absolute(path).lexically_normal().generic_string();
        }

        void SyncBufferFromText(SourceDocument& document)
        {
            document.EditBuffer.assign(document.Text.begin(), document.Text.end());
            document.EditBuffer.push_back('\0');
            if (document.EditBuffer.size() < 4096)
                document.EditBuffer.resize(4096, '\0');
        }

        int ComputeOffsetForLineCol(std::string_view text, int targetLine, int targetColumn)
        {
            if (targetLine <= 1 && targetColumn <= 1)
                return 0;

            int line = 1;
            std::size_t index = 0;
            while (index < text.size() && line < targetLine)
            {
                if (text[index] == '\n')
                    ++line;
                ++index;
            }

            int col = 1;
            while (index < text.size() && text[index] != '\n' && col < targetColumn)
            {
                ++col;
                ++index;
            }
            return static_cast<int>(index);
        }

        void ComputeLineColFromOffset(std::string_view text, int offset, int& outLine, int& outColumn)
        {
            const std::size_t clamped = std::min<std::size_t>(
                static_cast<std::size_t>(std::max(0, offset)), text.size());
            outLine = 1;
            outColumn = 1;
            for (std::size_t i = 0; i < clamped; ++i)
            {
                if (text[i] == '\n')
                {
                    ++outLine;
                    outColumn = 1;
                }
                else
                {
                    ++outColumn;
                }
            }
        }

        struct CallbackState
        {
            SourceDocument* Document = nullptr;
            int PreviousLength = 0;
            int PreviousCursor = 0;
        };

        int SourceInputTextCallback(ImGuiInputTextCallbackData* data)
        {
            auto* state = static_cast<CallbackState*>(data->UserData);
            if (!state || !state->Document)
                return 0;
            SourceDocument& doc = *state->Document;

            if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
            {
                const std::size_t newSize = static_cast<std::size_t>(std::max(data->BufSize, 1));
                doc.EditBuffer.resize(newSize, '\0');
                data->Buf = doc.EditBuffer.data();
                return 0;
            }

            if (!doc.PlainText && data->EventFlag == ImGuiInputTextFlags_CallbackEdit)
            {
                // Expand typed tab into 4 spaces so text width matches syntax overlay.
                if (data->BufTextLen == state->PreviousLength + 1 &&
                    data->CursorPos > 0 &&
                    data->CursorPos <= data->BufTextLen &&
                    data->Buf[data->CursorPos - 1] == '\t')
                {
                    const int tabPos = data->CursorPos - 1;
                    data->DeleteChars(tabPos, 1);
                    data->InsertChars(tabPos, "    ");
                }
                // Auto-indent when a newline was inserted.
                else if (data->BufTextLen == state->PreviousLength + 1 &&
                    data->CursorPos > 0 &&
                    data->CursorPos <= data->BufTextLen &&
                    data->Buf[data->CursorPos - 1] == '\n')
                {
                    const int nlPos = data->CursorPos - 1;
                    int lineStart = nlPos;
                    while (lineStart > 0 && data->Buf[lineStart - 1] != '\n')
                        --lineStart;
                    std::string indent;
                    for (int i = lineStart; i < nlPos; ++i)
                    {
                        const char ch = data->Buf[i];
                        if (ch == ' ' || ch == '\t')
                            indent += ch;
                        else
                            break;
                    }
                    if (!indent.empty())
                        data->InsertChars(data->CursorPos, indent.c_str());
                }
            }

            if (data->EventFlag == ImGuiInputTextFlags_CallbackAlways)
            {
                if (doc.PendingGotoLine > 0)
                {
                    const std::string_view view(data->Buf, static_cast<std::size_t>(data->BufTextLen));
                    const int offset = ComputeOffsetForLineCol(view, doc.PendingGotoLine, doc.PendingGotoColumn);
                    data->CursorPos = offset;
                    data->SelectionStart = offset;
                    data->SelectionEnd = offset;
                    doc.PendingGotoLine = 0;
                    doc.PendingGotoColumn = 1;
                }
                doc.CursorByteOffset = data->CursorPos;
                const std::string_view view(data->Buf, static_cast<std::size_t>(data->BufTextLen));
                ComputeLineColFromOffset(view, data->CursorPos, doc.CursorLine, doc.CursorColumn);
            }
            return 0;
        }

        const std::unordered_set<std::string_view>& CppKeywords()
        {
            static const std::unordered_set<std::string_view> keywords{
                "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor",
                "bool", "break", "case", "catch", "char", "char8_t", "char16_t", "char32_t",
                "class", "compl", "concept", "const", "consteval", "constexpr", "constinit",
                "const_cast", "continue", "co_await", "co_return", "co_yield", "decltype",
                "default", "delete", "do", "double", "dynamic_cast", "else", "enum",
                "explicit", "export", "extern", "false", "float", "for", "friend", "goto",
                "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept",
                "not", "not_eq", "nullptr", "operator", "or", "or_eq", "private",
                "protected", "public", "register", "reinterpret_cast", "requires", "return",
                "short", "signed", "sizeof", "static", "static_assert", "static_cast",
                "struct", "switch", "template", "this", "thread_local", "throw", "true",
                "try", "typedef", "typeid", "typename", "union", "unsigned", "using",
                "virtual", "void", "volatile", "wchar_t", "while", "xor", "xor_eq",
                "override", "final"
            };
            return keywords;
        }

        const std::unordered_set<std::string_view>& ReflectionKeywords()
        {
            static const std::unordered_set<std::string_view> keywords{
                "NObject", "NCLASS", "NPROPERTY", "NFUNCTION", "NSTRUCT", "NENUM",
                "NClass", "NProperty", "NFunction", "NStruct", "NEnum", "NRegistry"
            };
            return keywords;
        }

        bool IsIdentifierStart(char ch) noexcept
        {
            const unsigned char uch = static_cast<unsigned char>(ch);
            return std::isalpha(uch) || ch == '_';
        }

        bool IsIdentifierBody(char ch) noexcept
        {
            const unsigned char uch = static_cast<unsigned char>(ch);
            return std::isalnum(uch) || ch == '_';
        }

        struct CodeSymbol
        {
            std::string Display;
            int Line = 1;
        };

        std::vector<CodeSymbol> ExtractSymbols(std::string_view text)
        {
            std::vector<CodeSymbol> symbols;
            int lineNumber = 1;
            std::size_t pos = 0;
            while (pos < text.size())
            {
                const std::size_t lineEnd = text.find('\n', pos);
                const std::size_t end = lineEnd == std::string_view::npos ? text.size() : lineEnd;
                std::string_view line = text.substr(pos, end - pos);
                while (!line.empty() && std::isspace(static_cast<unsigned char>(line.front())))
                    line.remove_prefix(1);

                const bool interesting =
                    line.rfind("class ", 0) == 0 ||
                    line.rfind("struct ", 0) == 0 ||
                    line.rfind("enum ", 0) == 0 ||
                    line.rfind("namespace ", 0) == 0 ||
                    (line.find('(') != std::string_view::npos &&
                     line.rfind("#", 0) != 0 &&
                     line.rfind("//", 0) != 0 &&
                     line.rfind("if", 0) != 0 &&
                     line.rfind("for", 0) != 0 &&
                     line.rfind("while", 0) != 0 &&
                     line.rfind("switch", 0) != 0 &&
                     line.rfind("return", 0) != 0);

                if (interesting && line.size() <= 96)
                {
                    std::string display{line};
                    while (!display.empty() && (display.back() == '{' || display.back() == ' ' || display.back() == '\r'))
                        display.pop_back();
                    if (!display.empty())
                        symbols.push_back(CodeSymbol{std::move(display), lineNumber});
                }

                if (lineEnd == std::string_view::npos)
                    break;
                pos = lineEnd + 1;
                ++lineNumber;
            }
            return symbols;
        }

        void RenderHighlightedCppLine(
            ImDrawList* drawList,
            ImVec2 origin,
            std::string_view line,
            bool& inBlockComment)
        {
            constexpr ImU32 colorDefault = IM_COL32(226, 229, 235, 255);
            constexpr ImU32 colorKeyword = IM_COL32(217, 130, 82, 255);
            constexpr ImU32 colorReflection = IM_COL32(115, 198, 178, 255);
            constexpr ImU32 colorString = IM_COL32(174, 209, 135, 255);
            constexpr ImU32 colorComment = IM_COL32(126, 134, 146, 255);
            constexpr ImU32 colorNumber = IM_COL32(168, 195, 226, 255);
            constexpr ImU32 colorPreproc = IM_COL32(198, 152, 219, 255);

            float x = origin.x;
            const float y = origin.y;
            std::size_t i = 0;

            auto emitSpan = [&](std::size_t start, std::size_t end, ImU32 color) {
                if (end <= start)
                    return;
                const char* beginPtr = line.data() + start;
                const char* endPtr = line.data() + end;
                drawList->AddText(ImVec2(x, y), color, beginPtr, endPtr);
                x += ImGui::CalcTextSize(beginPtr, endPtr).x;
            };

            // Preprocessor directive
            {
                std::size_t ws = 0;
                while (ws < line.size() && (line[ws] == ' ' || line[ws] == '\t'))
                    ++ws;
                if (!inBlockComment && ws < line.size() && line[ws] == '#')
                {
                    emitSpan(0, line.size(), colorPreproc);
                    return;
                }
            }

            while (i < line.size())
            {
                if (inBlockComment)
                {
                    const std::size_t close = line.find("*/", i);
                    if (close == std::string_view::npos)
                    {
                        emitSpan(i, line.size(), colorComment);
                        return;
                    }
                    emitSpan(i, close + 2, colorComment);
                    i = close + 2;
                    inBlockComment = false;
                    continue;
                }

                if (i + 1 < line.size() && line[i] == '/' && line[i + 1] == '/')
                {
                    emitSpan(i, line.size(), colorComment);
                    return;
                }

                if (i + 1 < line.size() && line[i] == '/' && line[i + 1] == '*')
                {
                    const std::size_t close = line.find("*/", i + 2);
                    if (close == std::string_view::npos)
                    {
                        emitSpan(i, line.size(), colorComment);
                        inBlockComment = true;
                        return;
                    }
                    emitSpan(i, close + 2, colorComment);
                    i = close + 2;
                    continue;
                }

                if (line[i] == '"' || line[i] == '\'')
                {
                    const char quote = line[i];
                    std::size_t end = i + 1;
                    while (end < line.size())
                    {
                        if (line[end] == '\\' && end + 1 < line.size())
                        {
                            end += 2;
                            continue;
                        }
                        if (line[end] == quote)
                        {
                            ++end;
                            break;
                        }
                        ++end;
                    }
                    emitSpan(i, end, colorString);
                    i = end;
                    continue;
                }

                if (std::isdigit(static_cast<unsigned char>(line[i])))
                {
                    std::size_t end = i + 1;
                    while (end < line.size() &&
                        (std::isalnum(static_cast<unsigned char>(line[end])) || line[end] == '.' || line[end] == '\''))
                        ++end;
                    emitSpan(i, end, colorNumber);
                    i = end;
                    continue;
                }

                if (IsIdentifierStart(line[i]))
                {
                    std::size_t end = i + 1;
                    while (end < line.size() && IsIdentifierBody(line[end]))
                        ++end;
                    const std::string_view word = line.substr(i, end - i);
                    ImU32 color = colorDefault;
                    if (ReflectionKeywords().contains(word))
                        color = colorReflection;
                    else if (CppKeywords().contains(word))
                        color = colorKeyword;
                    emitSpan(i, end, color);
                    i = end;
                    continue;
                }

                std::size_t end = i + 1;
                while (end < line.size() &&
                    !IsIdentifierStart(line[end]) &&
                    !std::isdigit(static_cast<unsigned char>(line[end])) &&
                    line[end] != '"' && line[end] != '\'' && line[end] != '/')
                {
                    ++end;
                }
                emitSpan(i, end, colorDefault);
                i = end;
            }
        }
    }

    CodeEditorPanel::CodeEditorPanel() : EditorPanel("C++ Editor") {}

    bool CodeEditorPanel::IsSupportedSourcePath(const std::filesystem::path& path) noexcept
    {
        return IsSourceExtension(path);
    }

    bool CodeEditorPanel::IsSupportedTextPath(const std::filesystem::path& path) noexcept
    {
        return IsTextExtension(path);
    }

    bool CodeEditorPanel::IsSupportedDocumentPath(const std::filesystem::path& path) noexcept
    {
        return IsSourceExtension(path) || IsTextExtension(path);
    }

    bool CodeEditorPanel::OpenSource(std::filesystem::path path, std::string* error)
    {
        if (error)
            error->clear();
        if (path.empty())
        {
            if (error)
                *error = "Source path cannot be empty.";
            return false;
        }

        const std::filesystem::path normalized = std::filesystem::absolute(path).lexically_normal();
        const bool isPlainText = IsTextExtension(normalized);
        if (!IsSourceExtension(normalized) && !isPlainText)
        {
            if (error)
                *error = "Only C/C++ source files or .txt text files can be opened in the editor.";
            return false;
        }

        const std::string key = NormalizeKey(normalized);
        if (auto it = m_Documents.find(key); it != m_Documents.end())
        {
            it->second.FocusRequested = true;
            m_ActiveKey = key;
            m_ActiveDocumentPath = it->second.Path;
            SetOpen(true);
            return true;
        }

        std::string text;
        if (!ReadText(normalized, text, error))
            return false;

        bool hasUtf8Bom = false;
        std::string encodingError;
        if (!IsValidUtf8Text(text, hasUtf8Bom, encodingError))
        {
            if (error)
                *error = encodingError + " (" + normalized.string() + ")";
            return false;
        }

        SourceDocument document;
        document.Path = normalized;
        document.PlainText = isPlainText;
        document.HasUtf8Bom = hasUtf8Bom;
        if (hasUtf8Bom)
            text.erase(0, 3);
        document.Text = text;
        document.DiskText = std::move(text);
        document.Unsaved = false;
        document.FocusRequested = true;
        document.NeedsInitialDock = true;
        ReadFileStamp(document.Path, document.ObservedWriteTime, document.ObservedFileSize);
        SyncBufferFromText(document);

        m_Documents.emplace(key, std::move(document));
        m_ActiveKey = key;
        m_ActiveDocumentPath = normalized;
        SetOpen(true);
        return true;
    }

    bool CodeEditorPanel::OpenAtLocation(
        std::filesystem::path path,
        int line,
        int column,
        std::string* error)
    {
        if (!OpenSource(std::move(path), error))
            return false;
        const std::string key = NormalizeKey(m_ActiveDocumentPath);
        if (auto it = m_Documents.find(key); it != m_Documents.end())
        {
            it->second.PendingGotoLine = std::max(1, line);
            it->second.PendingGotoColumn = std::max(1, column);
            it->second.GoToLineInput = it->second.PendingGotoLine;
            it->second.FocusRequested = true;
        }
        return true;
    }

    SourceDocument* CodeEditorPanel::GetDocument(const std::filesystem::path& path) noexcept
    {
        const std::string key = NormalizeKey(path);
        auto it = m_Documents.find(key);
        return it == m_Documents.end() ? nullptr : &it->second;
    }

    const SourceDocument* CodeEditorPanel::GetDocument(const std::filesystem::path& path) const noexcept
    {
        const std::string key = NormalizeKey(path);
        auto it = m_Documents.find(key);
        return it == m_Documents.end() ? nullptr : &it->second;
    }

    bool CodeEditorPanel::SaveDocument(const std::filesystem::path& path, std::string* error)
    {
        if (error)
            error->clear();
        const std::string key = NormalizeKey(path);
        auto it = m_Documents.find(key);
        if (it == m_Documents.end())
        {
            if (error)
                *error = "Source document is not open.";
            return false;
        }
        it->second.Text.assign(it->second.EditBuffer.data());
        std::string contentToSave;
        if (it->second.HasUtf8Bom)
            contentToSave.append("\xEF\xBB\xBF", 3);
        contentToSave.append(it->second.Text);
        if (!WriteText(it->second.Path, contentToSave, error))
            return false;
        it->second.DiskText = it->second.Text;
        it->second.Unsaved = false;
        it->second.Warning.clear();
        it->second.ExternalWarning.clear();
        it->second.CloseConfirmPending = false;
        ReadFileStamp(it->second.Path, it->second.ObservedWriteTime, it->second.ObservedFileSize);
        return true;
    }

    bool CodeEditorPanel::SaveActive(std::string* error)
    {
        auto it = m_Documents.find(m_ActiveKey);
        if (it == m_Documents.end())
        {
            if (error)
                *error = "No active source document to save.";
            return false;
        }
        return SaveDocument(it->second.Path, error);
    }

    bool CodeEditorPanel::HandlePathMoved(
        const std::filesystem::path& oldPath,
        const std::filesystem::path& newPath,
        std::string* error)
    {
        if (error)
            error->clear();
        const std::string oldKey = NormalizeKey(oldPath);
        const std::string newKey = NormalizeKey(newPath);
        if (oldKey == newKey)
        {
            if (auto it = m_Documents.find(oldKey); it != m_Documents.end())
            {
                const std::filesystem::path normalizedNew =
                    std::filesystem::absolute(newPath).lexically_normal();
                it->second.Path = normalizedNew;
                m_ActiveDocumentPath = it->second.Path;
            }
            return true;
        }

        auto it = m_Documents.find(oldKey);
        if (it == m_Documents.end())
            return true;
        if (m_Documents.contains(newKey))
        {
            if (error)
                *error = "A source document is already open at the destination path: " + newPath.string();
            return false;
        }

        auto node = m_Documents.extract(it);
        node.key() = newKey;
        node.mapped().Path = std::filesystem::absolute(newPath).lexically_normal();
        ReadFileStamp(node.mapped().Path, node.mapped().ObservedWriteTime, node.mapped().ObservedFileSize);
        auto inserted = m_Documents.insert(std::move(node));
        if (oldKey == m_ActiveKey)
        {
            m_ActiveKey = newKey;
            m_ActiveDocumentPath = inserted.position->second.Path;
        }
        return true;
    }

    bool CodeEditorPanel::RefreshExternalChanges()
    {
        bool anyChanged = false;
        for (auto& [key, document] : m_Documents)
        {
            (void)key;
            std::error_code fsError;
            if (!std::filesystem::is_regular_file(document.Path, fsError) || fsError)
            {
                const std::string warning = "Source file no longer exists on disk: " + document.Path.string();
                if (document.ExternalWarning != warning)
                {
                    document.ExternalWarning = warning;
                    anyChanged = true;
                }
                continue;
            }

            std::filesystem::file_time_type writeTime{};
            std::uintmax_t fileSize = 0;
            if (!ReadFileStamp(document.Path, writeTime, fileSize))
                continue;
            if (writeTime == document.ObservedWriteTime && fileSize == document.ObservedFileSize)
                continue;

            document.ObservedWriteTime = writeTime;
            document.ObservedFileSize = fileSize;
            std::string diskText;
            std::string readError;
            if (!ReadText(document.Path, diskText, &readError))
            {
                document.ExternalWarning = "Could not read source file from disk: " + readError;
                anyChanged = true;
                continue;
            }

            if (diskText != document.DiskText)
            {
                document.ExternalWarning = document.Unsaved
                    ? "Source file was rewritten on disk while unsaved changes are open."
                    : "Source file was changed externally on disk. Reload from disk or save to overwrite.";
                anyChanged = true;
            }
            else if (!document.ExternalWarning.empty())
            {
                document.ExternalWarning.clear();
                anyChanged = true;
            }
        }
        return anyChanged;
    }

    bool CodeEditorPanel::ReloadDocument(const std::filesystem::path& path, std::string* error)
    {
        if (error)
            error->clear();
        const std::string key = NormalizeKey(path);
        auto it = m_Documents.find(key);
        if (it == m_Documents.end())
        {
            if (error)
                *error = "Source document is not open.";
            return false;
        }
        std::string text;
        if (!ReadText(it->second.Path, text, error))
            return false;
        bool hasUtf8Bom = false;
        std::string encodingError;
        if (!IsValidUtf8Text(text, hasUtf8Bom, encodingError))
        {
            if (error)
                *error = encodingError + " (" + it->second.Path.string() + ")";
            return false;
        }
        if (hasUtf8Bom)
            text.erase(0, 3);
        it->second.HasUtf8Bom = hasUtf8Bom;
        it->second.DiskText = text;
        it->second.Text = std::move(text);
        SyncBufferFromText(it->second);
        it->second.Unsaved = false;
        it->second.Warning.clear();
        it->second.ExternalWarning.clear();
        it->second.CloseConfirmPending = false;
        ReadFileStamp(it->second.Path, it->second.ObservedWriteTime, it->second.ObservedFileSize);
        return true;
    }

    bool CodeEditorPanel::CloseDocument(
        const std::filesystem::path& path,
        bool forceDiscard,
        std::string* error)
    {
        if (error)
            error->clear();
        const std::string key = NormalizeKey(path);
        auto it = m_Documents.find(key);
        if (it == m_Documents.end())
            return false;
        if (it->second.Unsaved && !forceDiscard)
        {
            it->second.CloseConfirmPending = true;
            it->second.Warning = "Unsaved changes will be lost. Save or discard before closing.";
            if (error)
                *error = it->second.Warning;
            return false;
        }

        const bool wasActive = (key == m_ActiveKey);
        m_Documents.erase(it);
        if (wasActive)
        {
            if (m_Documents.empty())
            {
                m_ActiveKey.clear();
                m_ActiveDocumentPath.clear();
            }
            else
            {
                m_ActiveKey = m_Documents.begin()->first;
                m_ActiveDocumentPath = m_Documents.begin()->second.Path;
            }
        }
        return true;
    }

    bool CodeEditorPanel::CloseActive(std::string* error)
    {
        auto it = m_Documents.find(m_ActiveKey);
        if (it == m_Documents.end())
            return false;
        return CloseDocument(it->second.Path, false, error);
    }

    void CodeEditorPanel::RenderDocumentWindow(
        const std::string& key,
        SourceDocument& document,
        PanelContext& context,
        std::vector<std::string>& closedKeys)
    {
        if (m_DefaultDockId != 0 && (document.NeedsInitialDock || m_RedockDocuments))
        {
            ImGui::SetNextWindowDockID(m_DefaultDockId,
                m_RedockDocuments ? ImGuiCond_Always : ImGuiCond_FirstUseEver);
            document.NeedsInitialDock = false;
        }
        if (document.FocusRequested)
        {
            ImGui::SetNextWindowFocus();
            document.FocusRequested = false;
        }

        ImGui::SetNextWindowSize(ImVec2(760.0f, 520.0f), ImGuiCond_FirstUseEver);
        const std::string windowTitle = document.Path.filename().string() + "###CodeEditor:" + key;
        ImGuiWindowFlags windowFlags = document.Unsaved ? ImGuiWindowFlags_UnsavedDocument : ImGuiWindowFlags_None;
        bool open = true;
        const bool visible = ImGui::Begin(windowTitle.c_str(), &open, windowFlags);

        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
        {
            m_ActiveKey = key;
            m_ActiveDocumentPath = document.Path;
            if (context.Owner)
                context.Owner->SetFocusedPanel(FocusedEditorPanel::CodeEditor);
        }

        if (!open)
        {
            if (document.Unsaved)
            {
                document.CloseConfirmPending = true;
                document.Warning = "Unsaved changes: save before closing or discard them.";
                open = true;
            }
            else
            {
                closedKeys.push_back(key);
                ImGui::End();
                return;
            }
        }

        if (!visible)
        {
            ImGui::End();
            return;
        }

        // Toolbar
        if (ImGui::SmallButton("Save"))
        {
            std::string error;
            if (!SaveDocument(document.Path, &error))
            {
                if (context.ConsoleMessages)
                    context.ConsoleMessages->push_back(error);
            }
            else if (context.ConsoleMessages)
            {
                context.ConsoleMessages->push_back("Saved " + document.Path.string());
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Close"))
        {
            if (document.Unsaved)
            {
                document.CloseConfirmPending = true;
                document.Warning = "Unsaved changes: save before closing or discard them.";
            }
            else
            {
                closedKeys.push_back(key);
                ImGui::End();
                return;
            }
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(72.0f);
        if (ImGui::InputInt("##GoToLine", &document.GoToLineInput, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue))
        {
            document.PendingGotoLine = std::max(1, document.GoToLineInput);
            document.PendingGotoColumn = 1;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Go"))
        {
            document.PendingGotoLine = std::max(1, document.GoToLineInput);
            document.PendingGotoColumn = 1;
        }
        if (!document.PlainText)
        {
            ImGui::SameLine();
            const auto symbols = ExtractSymbols(document.Text);
            ImGui::SetNextItemWidth(200.0f);
            if (ImGui::BeginCombo("##Symbols", "Symbols..."))
            {
                for (const CodeSymbol& sym : symbols)
                {
                    const std::string label = "L" + std::to_string(sym.Line) + ": " + sym.Display;
                    if (ImGui::Selectable(label.c_str()))
                    {
                        document.PendingGotoLine = sym.Line;
                        document.PendingGotoColumn = 1;
                        document.GoToLineInput = sym.Line;
                    }
                }
                ImGui::EndCombo();
            }
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", document.Path.string().c_str());

        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
            ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false))
        {
            std::string error;
            if (!SaveDocument(document.Path, &error))
            {
                if (context.ConsoleMessages)
                    context.ConsoleMessages->push_back(error);
            }
            else if (context.ConsoleMessages)
            {
                context.ConsoleMessages->push_back("Saved " + document.Path.string());
            }
        }

        if (!document.Warning.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.25f, 1.0f), "%s", document.Warning.c_str());
            if (document.CloseConfirmPending)
            {
                if (ImGui::SmallButton("Save & Close"))
                {
                    std::string error;
                    if (SaveDocument(document.Path, &error))
                    {
                        closedKeys.push_back(key);
                        ImGui::End();
                        return;
                    }
                    if (context.ConsoleMessages)
                        context.ConsoleMessages->push_back(error);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Discard & Close"))
                {
                    closedKeys.push_back(key);
                    ImGui::End();
                    return;
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Cancel"))
                {
                    document.CloseConfirmPending = false;
                    document.Warning.clear();
                }
            }
            else if (ImGui::SmallButton("Discard unsaved changes"))
            {
                document.Text = document.DiskText;
                SyncBufferFromText(document);
                document.Unsaved = false;
                document.Warning.clear();
            }
        }

        if (!document.ExternalWarning.empty())
        {
            ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.3f, 1.0f), "%s", document.ExternalWarning.c_str());
            if (ImGui::SmallButton("Reload from disk"))
            {
                std::string error;
                if (!ReloadDocument(document.Path, &error) && context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back(error);
            }
        }

        // Collect line diagnostics for this file
        std::vector<const Scripting::BuildDiagnostic*> fileDiagnostics;
        if (context.BuildDiagnostics)
        {
            for (const Scripting::BuildDiagnostic& diag : *context.BuildDiagnostics)
            {
                if (!diag.File.empty() && NormalizeKey(diag.File) == key)
                    fileDiagnostics.push_back(&diag);
            }
        }

        // Count lines and max line width for scrolling canvas
        int totalLines = 1;
        float maxLineWidth = 0.0f;
        {
            std::size_t lineStart = 0;
            for (std::size_t i = 0; i <= document.Text.size(); ++i)
            {
                if (i == document.Text.size() || document.Text[i] == '\n')
                {
                    const float w = ImGui::CalcTextSize(
                        document.Text.data() + lineStart,
                        document.Text.data() + i).x;
                    maxLineWidth = std::max(maxLineWidth, w);
                    if (i < document.Text.size())
                    {
                        ++totalLines;
                        lineStart = i + 1;
                    }
                }
            }
        }

        const float lineHeight = ImGui::GetFontSize();
        const ImGuiStyle& style = ImGui::GetStyle();
        const float statusHeight = lineHeight + style.FramePadding.y * 2.0f + 4.0f;
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImVec2 scrollSize(avail.x, std::max(avail.y - statusHeight, 120.0f));

        ImGui::BeginChild(
            "##CodeScroll",
            scrollSize,
            ImGuiChildFlags_Borders,
            ImGuiWindowFlags_HorizontalScrollbar);

        const float gutterWidth = std::max(44.0f, ImGui::CalcTextSize("99999").x + 14.0f);
        const float contentHeight = std::max(
            scrollSize.y - style.ScrollbarSize - 4.0f,
            static_cast<float>(totalLines) * lineHeight + style.FramePadding.y * 2.0f + lineHeight * 2.0f);
        const float editorWidth = std::max(
            avail.x - gutterWidth - style.ScrollbarSize - 12.0f,
            maxLineWidth + 80.0f);

        if (document.PendingGotoLine > 0)
        {
            const float targetY = static_cast<float>(document.PendingGotoLine - 1) * lineHeight;
            const float centeredY = std::max(0.0f, targetY - scrollSize.y * 0.35f);
            ImGui::SetScrollY(centeredY);
        }

        const ImVec2 canvasOrigin = ImGui::GetCursorScreenPos();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        // Draw gutter background
        drawList->AddRectFilled(
            canvasOrigin,
            ImVec2(canvasOrigin.x + gutterWidth, canvasOrigin.y + contentHeight),
            IM_COL32(28, 30, 35, 255));
        drawList->AddLine(
            ImVec2(canvasOrigin.x + gutterWidth - 1.0f, canvasOrigin.y),
            ImVec2(canvasOrigin.x + gutterWidth - 1.0f, canvasOrigin.y + contentHeight),
            IM_COL32(55, 58, 66, 255));

        const float textStartY = canvasOrigin.y + style.FramePadding.y;
        const float textStartX = canvasOrigin.x + gutterWidth + style.FramePadding.x;

        // Active line highlight
        if (document.CursorLine >= 1 && document.CursorLine <= totalLines)
        {
            const float activeY = textStartY + static_cast<float>(document.CursorLine - 1) * lineHeight;
            drawList->AddRectFilled(
                ImVec2(canvasOrigin.x + gutterWidth, activeY),
                ImVec2(canvasOrigin.x + gutterWidth + editorWidth, activeY + lineHeight),
                IM_COL32(255, 255, 255, 14));
        }

        // Diagnostic line highlights
        for (const auto* diag : fileDiagnostics)
        {
            if (diag->Line >= 1 && diag->Line <= totalLines)
            {
                const float diagY = textStartY + static_cast<float>(diag->Line - 1) * lineHeight;
                const bool isError = diag->Severity.find("error") != std::string::npos;
                const ImU32 bg = isError ? IM_COL32(215, 65, 65, 42) : IM_COL32(220, 165, 55, 36);
                drawList->AddRectFilled(
                    ImVec2(canvasOrigin.x + gutterWidth, diagY),
                    ImVec2(canvasOrigin.x + gutterWidth + editorWidth, diagY + lineHeight),
                    bg);
            }
        }

        // Position InputTextMultiline right next to the gutter
        ImGui::SetCursorScreenPos(ImVec2(canvasOrigin.x + gutterWidth, canvasOrigin.y));

        if (document.EditBuffer.empty())
            SyncBufferFromText(document);

        CallbackState callbackState{
            &document,
            static_cast<int>(document.Text.size()),
            document.CursorByteOffset
        };

        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        const ImGuiInputTextFlags inputFlags =
            ImGuiInputTextFlags_AllowTabInput |
            ImGuiInputTextFlags_CallbackResize |
            ImGuiInputTextFlags_CallbackEdit |
            ImGuiInputTextFlags_CallbackAlways;

        ImGui::InputTextMultiline(
            "##SourceText",
            document.EditBuffer.data(),
            document.EditBuffer.size(),
            ImVec2(editorWidth, contentHeight),
            inputFlags,
            SourceInputTextCallback,
            &callbackState);
        const bool editorFocused = ImGui::IsItemActive() || ImGui::IsItemFocused();
        ImGui::PopStyleColor(2);

        document.Text.assign(document.EditBuffer.data());
        document.Unsaved = document.Text != document.DiskText;

        // Render line numbers + C++ syntax highlighting over visible region
        const ImVec2 clipMin = drawList->GetClipRectMin();
        const ImVec2 clipMax = drawList->GetClipRectMax();
        const int firstVisibleLine = std::max(1, static_cast<int>((clipMin.y - textStartY) / lineHeight) + 1);
        const int lastVisibleLine = std::min(totalLines, static_cast<int>((clipMax.y - textStartY) / lineHeight) + 2);

        bool inBlockComment = false;
        int currentLine = 1;
        std::size_t pos = 0;
        const std::string_view fullText{document.Text};
        while (pos <= fullText.size())
        {
            const std::size_t lineEnd = fullText.find('\n', pos);
            const std::size_t end = lineEnd == std::string_view::npos ? fullText.size() : lineEnd;
            const std::string_view lineView = fullText.substr(pos, end - pos);

            if (currentLine >= firstVisibleLine && currentLine <= lastVisibleLine)
            {
                const float y = textStartY + static_cast<float>(currentLine - 1) * lineHeight;
                const std::string lineNumText = std::to_string(currentLine);
                const float numWidth = ImGui::CalcTextSize(lineNumText.c_str()).x;
                const ImU32 numColor = (currentLine == document.CursorLine)
                    ? IM_COL32(230, 175, 115, 255)
                    : IM_COL32(128, 134, 145, 255);
                drawList->AddText(
                    ImVec2(canvasOrigin.x + gutterWidth - numWidth - 8.0f, y),
                    numColor,
                    lineNumText.c_str());

                if (document.PlainText)
                {
                    drawList->AddText(
                        ImVec2(textStartX, y),
                        IM_COL32(226, 229, 235, 255),
                        lineView.data(),
                        lineView.data() + lineView.size());
                }
                else
                {
                    RenderHighlightedCppLine(drawList, ImVec2(textStartX, y), lineView, inBlockComment);
                }

                if (editorFocused && currentLine == document.CursorLine)
                {
                    const std::size_t colChars = std::min<std::size_t>(
                        static_cast<std::size_t>(std::max(0, document.CursorColumn - 1)), lineView.size());
                    const float cursorOffsetX = ImGui::CalcTextSize(
                        lineView.data(), lineView.data() + colChars).x;
                    const float cx = textStartX + cursorOffsetX;
                    const float blinkAlpha = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 6.0f);
                    if (blinkAlpha > 0.25f)
                        drawList->AddLine(ImVec2(cx, y), ImVec2(cx, y + lineHeight), IM_COL32(235, 185, 125, 255), 1.5f);
                }
            }
            else
            {
                // Maintain multi-line block comment state above visible region
                std::size_t scan = 0;
                while (scan < lineView.size())
                {
                    if (inBlockComment)
                    {
                        const std::size_t close = lineView.find("*/", scan);
                        if (close == std::string_view::npos)
                            break;
                        inBlockComment = false;
                        scan = close + 2;
                    }
                    else
                    {
                        if (scan + 1 < lineView.size() && lineView[scan] == '/' && lineView[scan + 1] == '/')
                            break;
                        if (scan + 1 < lineView.size() && lineView[scan] == '/' && lineView[scan + 1] == '*')
                        {
                            const std::size_t close = lineView.find("*/", scan + 2);
                            if (close == std::string_view::npos)
                            {
                                inBlockComment = true;
                                break;
                            }
                            scan = close + 2;
                        }
                        else
                        {
                            ++scan;
                        }
                    }
                }
            }

            if (lineEnd == std::string_view::npos)
                break;
            pos = lineEnd + 1;
            ++currentLine;
        }

        ImGui::EndChild();

        // Status bar
        ImGui::TextDisabled(
            "Ln %d, Col %d  |  %d lines  |  %s  |  %s  |  %s",
            document.CursorLine,
            document.CursorColumn,
            totalLines,
            document.PlainText ? "Plain Text" : "C++",
            document.HasUtf8Bom ? "UTF-8 BOM" : "UTF-8",
            document.Unsaved ? "Modified" : "Saved");

        ImGui::End();
    }

    void CodeEditorPanel::Render(PanelContext& context)
    {
        if (!IsOpen())
            return;

        (void)RefreshExternalChanges();

        if (m_Documents.empty())
        {
            bool open = IsOpen();
            ApplyPanelRedock(*this);
            if (ImGui::Begin(GetName(), &open))
            {
                if (context.Owner && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
                    context.Owner->SetFocusedPanel(FocusedEditorPanel::CodeEditor);
                if (m_DefaultDockId == 0)
                    m_DefaultDockId = ImGui::GetWindowDockID();
                ImGui::TextDisabled("Double-click a .cpp, .h, or .txt file in the Content Browser to open it.");
            }
            ImGui::End();
            SetOpen(open);
            return;
        }

        if (ConsumePanelRedockRequest())
        {
            m_RedockDocuments = true;
            if (auto active = m_Documents.find(m_ActiveKey); active != m_Documents.end())
                active->second.FocusRequested = true;
        }

        std::vector<std::string> closedKeys;
        for (auto& [key, document] : m_Documents)
            RenderDocumentWindow(key, document, context, closedKeys);
        m_RedockDocuments = false;

        for (const std::string& closedKey : closedKeys)
        {
            auto it = m_Documents.find(closedKey);
            if (it != m_Documents.end())
                (void)CloseDocument(it->second.Path, true);
        }
    }
}
