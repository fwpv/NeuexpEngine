#include "localization.h"
#include "detail/text_format.h"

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
}

bool Localization::parseTable(std::string_view text, std::map<std::string, Table>& result,
    StorageError& error)
{
    std::map<std::string, Table> candidate;
    std::set<std::string> sections;
    std::set<std::string> keys;
    std::string currentSection;
    std::string currentKey;
    std::size_t currentTranslations = 0;
    bool hasHeader = false;
    bool hasSection = false;
    Detail::LineReader lines(text);
    std::string_view raw;
    int lineNumber = 0;
    while (lines.next(raw)) {
        ++lineNumber;
        const std::string_view line = Detail::trim(raw);
        if (line.empty() || line.front() == '#') {
            continue;
        }

        if (!hasHeader) {
            if (!Detail::parseHeader(line, HeaderName, FormatVersion, lineNumber, error)) {
                return false;
            }
            hasHeader = true;
            continue;
        }

        if (line.front() == '[') {
            if (line.size() < 3 || line.back() != ']') {
                error = invalidFormatError(lineNumber, "invalid section header.");
                return false;
            }
            const std::string_view name = line.substr(1, line.size() - 2);
            if (!Detail::validName(name)) {
                error = invalidFormatError(lineNumber, "invalid section name.");
                return false;
            }
            if (!currentKey.empty() && currentTranslations == 0) {
                error = invalidFormatError(lineNumber,
                    "key '" + currentKey + "' has no translations.");
                return false;
            }
            currentKey.clear();
            currentTranslations = 0;
            std::string section(name);
            if (!sections.insert(section).second) {
                error = invalidFormatError(lineNumber, "duplicate section: " + section + ".");
                return false;
            }
            currentSection = std::move(section);
            hasSection = true;
            continue;
        }

        const std::size_t equals = line.find('=');
        if (equals != std::string_view::npos) {
            if (!hasSection) {
                error = invalidFormatError(lineNumber,
                    "a translation appears before the first section.");
                return false;
            }
            if (currentKey.empty()) {
                error = invalidFormatError(lineNumber, "a translation appears before a key.");
                return false;
            }
            const std::string_view code = Detail::trim(line.substr(0, equals));
            const std::string_view valueText = Detail::trim(line.substr(equals + 1));
            if (!Detail::validName(code)) {
                error = invalidFormatError(lineNumber, "invalid language code.");
                return false;
            }
            std::string value;
            if (!Detail::parseQuotedString(valueText, value)) {
                error = invalidFormatError(lineNumber,
                    "invalid text for language " + std::string(code) + ".");
                return false;
            }
            Table& table = candidate[std::string(code)];
            if (table.find(currentKey) != table.end()) {
                error = invalidFormatError(lineNumber, "duplicate translation for language "
                    + std::string(code) + " in key '" + currentKey + "'.");
                return false;
            }
            table.emplace(currentKey, std::move(value));
            ++currentTranslations;
            continue;
        }

        if (!hasSection) {
            error = invalidFormatError(lineNumber, "a key appears before the first section.");
            return false;
        }
        if (!currentKey.empty() && currentTranslations == 0) {
            error = invalidFormatError(lineNumber, "key '" + currentKey + "' has no translations.");
            return false;
        }
        if (!Detail::validName(line)) {
            error = invalidFormatError(lineNumber, "invalid key: " + std::string(line) + ".");
            return false;
        }
        std::string fullKey = currentSection;
        fullKey += '.';
        fullKey += line;
        if (!keys.insert(fullKey).second) {
            error = invalidFormatError(lineNumber, "duplicate key: " + fullKey + ".");
            return false;
        }
        currentKey = std::move(fullKey);
        currentTranslations = 0;
    }

    if (!hasHeader) {
        error = invalidFormatError(lineNumber + 1, "missing the 'neuexp-lang <version>' header.");
        return false;
    }
    if (!currentKey.empty() && currentTranslations == 0) {
        error = invalidFormatError(lineNumber, "key '" + currentKey + "' has no translations.");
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
