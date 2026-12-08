#include "localization.h"
#include "detail/text_format.h"

#include <charconv>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace NeuexpEngine
{
namespace
{
constexpr char HeaderName[] = "neuexp-lang";

StorageError invalidFormat(int line, const std::string& message)
{
    return {StorageErrorCode::InvalidFormat,
        "Line " + std::to_string(line) + ": " + message};
}
}

bool Localization::parseTable(std::string_view text, std::map<std::string, Table>& result,
    StorageError& error)
{
    if (text.size() >= 3
        && static_cast<unsigned char>(text[0]) == 0xEF
        && static_cast<unsigned char>(text[1]) == 0xBB
        && static_cast<unsigned char>(text[2]) == 0xBF) {
        text.remove_prefix(3);
    }

    std::map<std::string, Table> candidate;
    std::set<std::string> sections;
    std::set<std::string> keys;
    std::string currentSection;
    std::string currentKey;
    std::size_t currentTranslations = 0;
    bool hasHeader = false;
    bool hasSection = false;
    std::size_t start = 0;
    int lineNumber = 0;
    while (start < text.size()) {
        ++lineNumber;
        std::size_t end = start;
        while (end < text.size() && text[end] != '\n' && text[end] != '\r') {
            ++end;
        }
        const std::string_view raw = text.substr(start, end - start);
        if (end < text.size()) {
            if (text[end] == '\r' && end + 1 < text.size() && text[end + 1] == '\n') {
                end += 2;
            } else {
                ++end;
            }
        }
        start = end;

        const std::string_view line = Detail::trim(raw);
        if (line.empty() || line.front() == '#') {
            continue;
        }

        if (!hasHeader) {
            const std::size_t space = line.find_first_of(" \t");
            if (space == std::string_view::npos || line.substr(0, space) != HeaderName) {
                error = invalidFormat(lineNumber,
                    "expected the 'neuexp-lang <version>' header.");
                return false;
            }
            const std::string_view versionText = Detail::trim(line.substr(space));
            unsigned int version = 0;
            const auto conversion = std::from_chars(versionText.data(),
                versionText.data() + versionText.size(), version);
            if (versionText.empty() || conversion.ec != std::errc()
                || conversion.ptr != versionText.data() + versionText.size()) {
                error = invalidFormat(lineNumber, "invalid format version.");
                return false;
            }
            if (version != static_cast<unsigned int>(FormatVersion)) {
                error = {StorageErrorCode::UnsupportedVersion,
                    "Line " + std::to_string(lineNumber) + ": unsupported format version "
                        + std::to_string(version) + "; expected "
                        + std::to_string(FormatVersion) + "."};
                return false;
            }
            hasHeader = true;
            continue;
        }

        if (line.front() == '[') {
            if (line.size() < 3 || line.back() != ']') {
                error = invalidFormat(lineNumber, "invalid section header.");
                return false;
            }
            const std::string_view name = line.substr(1, line.size() - 2);
            if (!Detail::validName(name)) {
                error = invalidFormat(lineNumber, "invalid section name.");
                return false;
            }
            if (!currentKey.empty() && currentTranslations == 0) {
                error = invalidFormat(lineNumber,
                    "key '" + currentKey + "' has no translations.");
                return false;
            }
            currentKey.clear();
            currentTranslations = 0;
            std::string section(name);
            if (!sections.insert(section).second) {
                error = invalidFormat(lineNumber, "duplicate section: " + section + ".");
                return false;
            }
            currentSection = std::move(section);
            hasSection = true;
            continue;
        }

        const std::size_t equals = line.find('=');
        if (equals != std::string_view::npos) {
            if (!hasSection) {
                error = invalidFormat(lineNumber, "a translation appears before the first section.");
                return false;
            }
            if (currentKey.empty()) {
                error = invalidFormat(lineNumber, "a translation appears before a key.");
                return false;
            }
            const std::string_view code = Detail::trim(line.substr(0, equals));
            const std::string_view valueText = Detail::trim(line.substr(equals + 1));
            if (!Detail::validName(code)) {
                error = invalidFormat(lineNumber, "invalid language code.");
                return false;
            }
            std::string value;
            if (!Detail::parseQuotedString(valueText, value)) {
                error = invalidFormat(lineNumber,
                    "invalid text for language " + std::string(code) + ".");
                return false;
            }
            Table& table = candidate[std::string(code)];
            if (table.find(currentKey) != table.end()) {
                error = invalidFormat(lineNumber, "duplicate translation for language "
                    + std::string(code) + " in key '" + currentKey + "'.");
                return false;
            }
            table.emplace(currentKey, std::move(value));
            ++currentTranslations;
            continue;
        }

        if (!hasSection) {
            error = invalidFormat(lineNumber, "a key appears before the first section.");
            return false;
        }
        if (!currentKey.empty() && currentTranslations == 0) {
            error = invalidFormat(lineNumber, "key '" + currentKey + "' has no translations.");
            return false;
        }
        if (!Detail::validName(line)) {
            error = invalidFormat(lineNumber, "invalid key: " + std::string(line) + ".");
            return false;
        }
        std::string fullKey = currentSection;
        fullKey += '.';
        fullKey += line;
        if (!keys.insert(fullKey).second) {
            error = invalidFormat(lineNumber, "duplicate key: " + fullKey + ".");
            return false;
        }
        currentKey = std::move(fullKey);
        currentTranslations = 0;
    }

    if (!hasHeader) {
        error = invalidFormat(lineNumber + 1, "missing the 'neuexp-lang <version>' header.");
        return false;
    }
    if (!currentKey.empty() && currentTranslations == 0) {
        error = invalidFormat(lineNumber, "key '" + currentKey + "' has no translations.");
        return false;
    }
    result = std::move(candidate);
    error = {};
    return true;
}

bool Localization::parse(std::string_view text, StorageError& error)
{
    std::map<std::string, Table> parsed;
    if (!parseTable(text, parsed, error)) {
        return false;
    }
    languages = std::move(parsed);
    if (!current.empty() && languages.find(current) == languages.end()) {
        current.clear();
    }
    if (!fallback.empty() && languages.find(fallback) == languages.end()) {
        fallback.clear();
    }
    error = {};
    return true;
}

bool Localization::load(const std::filesystem::path& path, StorageError& error)
{
    if (path.empty() || !path.is_absolute() || path.filename().empty()) {
        error = {StorageErrorCode::InvalidPath,
            "The localization file path must be absolute and name a file."};
        return false;
    }

    std::error_code code;
    const bool exists = std::filesystem::exists(path, code);
    if (code) {
        error = {StorageErrorCode::Io,
            "Cannot check the localization file " + path.u8string() + ": " + code.message()};
        return false;
    }
    if (!exists) {
        error = {StorageErrorCode::Io,
            "The localization file does not exist: " + path.u8string()};
        return false;
    }
    const bool directory = std::filesystem::is_directory(path, code);
    if (code) {
        error = {StorageErrorCode::Io,
            "Cannot inspect the localization file " + path.u8string() + ": " + code.message()};
        return false;
    }
    if (directory) {
        error = {StorageErrorCode::Io,
            "The localization file path is a directory: " + path.u8string()};
        return false;
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = {StorageErrorCode::Io,
            "Cannot open the localization file: " + path.u8string()};
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());
    if (input.bad()) {
        error = {StorageErrorCode::Io,
            "Cannot read the localization file: " + path.u8string()};
        return false;
    }
    return parse(text, error);
}

bool Localization::hasLanguage(std::string_view code) const
{
    return languages.find(std::string(code)) != languages.end();
}

bool Localization::hasKey(std::string_view key) const
{
    const std::string name(key);
    for (const auto& entry : languages) {
        if (entry.second.find(name) != entry.second.end()) {
            return true;
        }
    }
    return false;
}

bool Localization::setLanguage(std::string_view code)
{
    if (!hasLanguage(code)) {
        return false;
    }
    current = std::string(code);
    return true;
}

bool Localization::setFallbackLanguage(std::string_view code)
{
    if (!hasLanguage(code)) {
        return false;
    }
    fallback = std::string(code);
    return true;
}

const std::string& Localization::language() const
{
    return current;
}

const std::string& Localization::fallbackLanguage() const
{
    return fallback;
}

std::string Localization::text(std::string_view key) const
{
    return text(key, current);
}

std::string Localization::text(std::string_view key, std::string_view code) const
{
    if (const std::string* value = find(key, code)) {
        return *value;
    }
    if (const std::string* value = find(key, fallback)) {
        return *value;
    }
    return std::string(key);
}

std::vector<std::string> Localization::keys(std::string_view code) const
{
    const auto languageIt = languages.find(std::string(code));
    if (languageIt == languages.end()) {
        return {};
    }
    std::vector<std::string> result;
    result.reserve(languageIt->second.size());
    for (const auto& entry : languageIt->second) {
        result.push_back(entry.first);
    }
    return result;
}

const std::string* Localization::find(std::string_view key, std::string_view code) const
{
    const auto languageIt = languages.find(std::string(code));
    if (languageIt == languages.end()) {
        return nullptr;
    }
    const auto textIt = languageIt->second.find(std::string(key));
    if (textIt == languageIt->second.end()) {
        return nullptr;
    }
    return &textIt->second;
}
}
