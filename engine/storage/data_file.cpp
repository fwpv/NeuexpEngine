#include "data_file.h"

#include <array>
#include <cassert>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace NeuexpEngine
{
namespace
{
constexpr char HeaderName[] = "neuexp-data";

std::string_view trim(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

StorageError invalidFormat(int line, const std::string& message)
{
    return {StorageErrorCode::InvalidFormat,
        "Line " + std::to_string(line) + ": " + message};
}

// std::to_chars даёт кратчайшее представление, которое читается обратно без потери значения.
std::string formatNumber(double value)
{
    std::array<char, std::numeric_limits<double>::max_digits10 + 16> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    assert(result.ec == std::errc());
    return std::string(buffer.data(), result.ptr);
}

void appendText(std::string& result, std::string_view text)
{
    constexpr char HexDigits[] = "0123456789ABCDEF";
    result += '"';
    for (const char symbol : text) {
        const unsigned char byte = static_cast<unsigned char>(symbol);
        switch (symbol) {
            case '\\':
                result += "\\\\";
                break;
            case '"':
                result += "\\\"";
                break;
            case '\n':
                result += "\\n";
                break;
            case '\r':
                result += "\\r";
                break;
            case '\t':
                result += "\\t";
                break;
            default:
                if (byte < 0x20 || byte == 0x7F) {
                    result += "\\x";
                    result += HexDigits[byte >> 4];
                    result += HexDigits[byte & 0x0F];
                } else {
                    result += symbol;
                }
                break;
        }
    }
    result += '"';
}
}

bool DataFile::validName(std::string_view name)
{
    if (name.empty()) {
        return false;
    }
    for (const char symbol : name) {
        const bool letter = (symbol >= 'A' && symbol <= 'Z')
            || (symbol >= 'a' && symbol <= 'z');
        const bool digit = symbol >= '0' && symbol <= '9';
        if (!letter && !digit && symbol != '_' && symbol != '-') {
            return false;
        }
    }
    return true;
}

bool DataFile::parseNumber(std::string_view text, double& result)
{
    if (text.empty()) {
        return false;
    }
    if (text.front() == '+') {
        text.remove_prefix(1);
    }
    if (text.empty() || text.find_first_of("xXpP") != std::string_view::npos) {
        return false;
    }
    double value = 0;
    const auto conversion = std::from_chars(text.data(), text.data() + text.size(), value);
    if (conversion.ec != std::errc() || conversion.ptr != text.data() + text.size()
        || !std::isfinite(value)) {
        return false;
    }
    result = value;
    return true;
}

bool DataFile::parseString(std::string_view text, std::string& result)
{
    if (text.size() < 2 || text.front() != '"') {
        return false;
    }
    std::string output;
    for (std::size_t index = 1; index < text.size(); ++index) {
        const char symbol = text[index];
        if (symbol == '"') {
            if (index + 1 != text.size()) {
                return false;
            }
            result = std::move(output);
            return true;
        }
        if (symbol == '\\') {
            if (index + 1 >= text.size()) {
                return false;
            }
            const char escape = text[++index];
            switch (escape) {
                case '\\':
                    output.push_back('\\');
                    break;
                case '"':
                    output.push_back('"');
                    break;
                case 'n':
                    output.push_back('\n');
                    break;
                case 'r':
                    output.push_back('\r');
                    break;
                case 't':
                    output.push_back('\t');
                    break;
                case 'x': {
                    if (text.size() - index < 3) {
                        return false;
                    }
                    const char* first = text.data() + index + 1;
                    const char* last = first + 2;
                    unsigned int byte = 0;
                    const auto conversion = std::from_chars(first, last, byte, 16);
                    if (conversion.ec != std::errc() || conversion.ptr != last) {
                        return false;
                    }
                    output.push_back(static_cast<char>(byte));
                    index += 2;
                    break;
                }
                default:
                    return false;
            }
            continue;
        }
        const unsigned char byte = static_cast<unsigned char>(symbol);
        if (byte < 0x20 || byte == 0x7F) {
            return false;
        }
        output.push_back(symbol);
    }
    return false;
}

bool DataFile::parseValue(std::string_view text, Value& result)
{
    if (text.empty()) {
        return false;
    }
    if (text.front() == '"') {
        std::string value;
        if (!parseString(text, value)) {
            return false;
        }
        result = Value{};
        result.type = ValueType::Text;
        result.text = std::move(value);
        return true;
    }
    if (text == "true" || text == "false") {
        result = Value{};
        result.type = ValueType::Flag;
        result.flag = text == "true";
        return true;
    }
    double number = 0;
    if (!parseNumber(text, number)) {
        return false;
    }
    result = Value{};
    result.type = ValueType::Number;
    result.number = number;
    return true;
}

bool DataFile::parseDocument(std::string_view text, Document& result, StorageError& error)
{
    if (text.size() >= 3
        && static_cast<unsigned char>(text[0]) == 0xEF
        && static_cast<unsigned char>(text[1]) == 0xBB
        && static_cast<unsigned char>(text[2]) == 0xBF) {
        text.remove_prefix(3);
    }

    Document document;
    std::string currentSection;
    bool hasSection = false;
    bool hasHeader = false;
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

        const std::string_view line = trim(raw);
        if (line.empty()) {
            continue;
        }

        if (!hasHeader) {
            const std::size_t space = line.find_first_of(" \t");
            if (space == std::string_view::npos || line.substr(0, space) != HeaderName) {
                error = invalidFormat(lineNumber,
                    "expected the 'neuexp-data <version>' header.");
                return false;
            }
            const std::string_view versionText = trim(line.substr(space));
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
            if (!validName(name)) {
                error = invalidFormat(lineNumber, "invalid section name.");
                return false;
            }
            currentSection = std::string(name);
            if (document.find(currentSection) != document.end()) {
                error = invalidFormat(lineNumber, "duplicate section: " + currentSection + ".");
                return false;
            }
            document.emplace(currentSection, Section{});
            hasSection = true;
            continue;
        }

        if (!hasSection) {
            error = invalidFormat(lineNumber, "a value appears before the first section.");
            return false;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
            error = invalidFormat(lineNumber, "expected 'key = value'.");
            return false;
        }
        const std::string_view key = trim(line.substr(0, equals));
        const std::string_view valueText = trim(line.substr(equals + 1));
        if (!validName(key)) {
            error = invalidFormat(lineNumber, "invalid key.");
            return false;
        }
        const auto sectionIt = document.find(currentSection);
        Section& entries = sectionIt->second;
        if (entries.find(std::string(key)) != entries.end()) {
            error = invalidFormat(lineNumber, "duplicate key: " + std::string(key) + ".");
            return false;
        }
        Value value;
        if (!parseValue(valueText, value)) {
            error = invalidFormat(lineNumber, "invalid value for key " + std::string(key) + ".");
            return false;
        }
        entries.emplace(std::string(key), std::move(value));
    }

    if (!hasHeader) {
        error = invalidFormat(lineNumber + 1, "missing the 'neuexp-data <version>' header.");
        return false;
    }
    result = std::move(document);
    error = {};
    return true;
}

bool DataFile::parse(std::string_view text, StorageError& error)
{
    Document parsed;
    if (!parseDocument(text, parsed, error)) {
        return false;
    }
    sections = std::move(parsed);
    error = {};
    return true;
}

std::string DataFile::serialize() const
{
    std::string result = HeaderName;
    result += ' ';
    result += std::to_string(FormatVersion);
    result += '\n';
    for (const auto& [name, entries] : sections) {
        result += '[';
        result += name;
        result += "]\n";
        for (const auto& [key, value] : entries) {
            result += key;
            result += " = ";
            switch (value.type) {
                case ValueType::Number:
                    result += formatNumber(value.number);
                    break;
                case ValueType::Flag:
                    result += value.flag ? "true" : "false";
                    break;
                case ValueType::Text:
                    appendText(result, value.text);
                    break;
            }
            result += '\n';
        }
    }
    return result;
}

bool DataFile::load(const std::filesystem::path& path, StorageError& error)
{
    if (path.empty() || !path.is_absolute()) {
        error = {StorageErrorCode::InvalidPath, "The data file path must be absolute."};
        return false;
    }

    std::error_code code;
    const bool exists = std::filesystem::exists(path, code);
    if (code) {
        error = {StorageErrorCode::Io,
            "Cannot check the data file " + path.u8string() + ": " + code.message()};
        return false;
    }
    if (!exists) {
        sections.clear();
        error = {};
        return true;
    }
    const bool directory = std::filesystem::is_directory(path, code);
    if (code) {
        error = {StorageErrorCode::Io,
            "Cannot inspect the data file " + path.u8string() + ": " + code.message()};
        return false;
    }
    if (directory) {
        error = {StorageErrorCode::Io, "The data file path is a directory: " + path.u8string()};
        return false;
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = {StorageErrorCode::Io, "Cannot open the data file: " + path.u8string()};
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());
    if (input.bad()) {
        error = {StorageErrorCode::Io, "Cannot read the data file: " + path.u8string()};
        return false;
    }

    DataFile candidate;
    if (!candidate.parse(text, error)) {
        return false;
    }
    sections = std::move(candidate.sections);
    error = {};
    return true;
}

bool DataFile::save(const std::filesystem::path& path, StorageError& error) const
{
    if (path.empty() || !path.is_absolute() || path.filename().empty()) {
        error = {StorageErrorCode::InvalidPath,
            "The data file path must be absolute and name a file."};
        return false;
    }

    std::error_code code;
    const std::filesystem::path parent = path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, code);
        if (code) {
            error = {StorageErrorCode::Io,
                "Cannot create the data directory " + parent.u8string() + ": " + code.message()};
            return false;
        }
    }

    std::filesystem::path temporary = path;
    temporary += ".tmp";
    const std::string text = serialize();
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            error = {StorageErrorCode::Io,
                "Cannot write the temporary data file: " + temporary.u8string()};
            return false;
        }
        output.write(text.data(), static_cast<std::streamsize>(text.size()));
        output.close();
        if (!output) {
            std::filesystem::remove(temporary, code);
            error = {StorageErrorCode::Io,
                "Cannot write the temporary data file: " + temporary.u8string()};
            return false;
        }
    }

    std::filesystem::rename(temporary, path, code);
    if (code) {
        std::filesystem::remove(temporary, code);
        error = {StorageErrorCode::Io,
            "Cannot replace the data file " + path.u8string() + ": " + code.message()};
        return false;
    }
    error = {};
    return true;
}

const DataFile::Value* DataFile::find(std::string_view section, std::string_view key) const
{
    const auto sectionIt = sections.find(std::string(section));
    if (sectionIt == sections.end()) {
        return nullptr;
    }
    const auto valueIt = sectionIt->second.find(std::string(key));
    if (valueIt == sectionIt->second.end()) {
        return nullptr;
    }
    return &valueIt->second;
}

bool DataFile::has(std::string_view section, std::string_view key) const
{
    return find(section, key) != nullptr;
}

ValueStatus DataFile::readNumber(std::string_view section, std::string_view key,
    double& value) const
{
    const Value* entry = find(section, key);
    if (entry == nullptr) {
        return ValueStatus::Missing;
    }
    if (entry->type != ValueType::Number) {
        return ValueStatus::WrongType;
    }
    value = entry->number;
    return ValueStatus::Ok;
}

ValueStatus DataFile::readText(std::string_view section, std::string_view key,
    std::string& value) const
{
    const Value* entry = find(section, key);
    if (entry == nullptr) {
        return ValueStatus::Missing;
    }
    if (entry->type != ValueType::Text) {
        return ValueStatus::WrongType;
    }
    value = entry->text;
    return ValueStatus::Ok;
}

ValueStatus DataFile::readFlag(std::string_view section, std::string_view key, bool& value) const
{
    const Value* entry = find(section, key);
    if (entry == nullptr) {
        return ValueStatus::Missing;
    }
    if (entry->type != ValueType::Flag) {
        return ValueStatus::WrongType;
    }
    value = entry->flag;
    return ValueStatus::Ok;
}

bool DataFile::setNumber(std::string_view section, std::string_view key, double value)
{
    if (!std::isfinite(value) || !validName(section) || !validName(key)) {
        return false;
    }
    Value entry;
    entry.type = ValueType::Number;
    entry.number = value;
    sections[std::string(section)][std::string(key)] = std::move(entry);
    return true;
}

bool DataFile::setText(std::string_view section, std::string_view key, std::string_view value)
{
    if (!validName(section) || !validName(key)) {
        return false;
    }
    Value entry;
    entry.type = ValueType::Text;
    entry.text = std::string(value);
    sections[std::string(section)][std::string(key)] = std::move(entry);
    return true;
}

bool DataFile::setFlag(std::string_view section, std::string_view key, bool value)
{
    if (!validName(section) || !validName(key)) {
        return false;
    }
    Value entry;
    entry.type = ValueType::Flag;
    entry.flag = value;
    sections[std::string(section)][std::string(key)] = std::move(entry);
    return true;
}
}
