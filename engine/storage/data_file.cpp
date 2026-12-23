#include "data_file.h"
#include "detail/text_format.h"

#include <algorithm>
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

StorageError invalidValueError(std::string_view section, std::string_view key)
{
    return {StorageErrorCode::InvalidFormat,
        "Invalid value: " + std::string(section) + "." + std::string(key) + "."};
}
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

bool DataFile::parseValue(std::string_view text, Value& result)
{
    if (text.empty()) {
        return false;
    }
    if (text.front() == '"') {
        std::string value;
        if (!Detail::parseQuotedString(text, value)) {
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
    Document document;
    std::string currentSection;
    bool hasSection = false;
    bool hasHeader = false;
    Detail::LineReader lines(text);
    std::string_view raw;
    int lineNumber = 0;
    while (lines.next(raw)) {
        ++lineNumber;
        const std::string_view line = Detail::trim(raw);
        if (line.empty()) {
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
            currentSection = std::string(name);
            if (document.find(currentSection) != document.end()) {
                error = invalidFormatError(lineNumber, "duplicate section: " + currentSection + ".");
                return false;
            }
            document.emplace(currentSection, Section{});
            hasSection = true;
            continue;
        }

        if (!hasSection) {
            error = invalidFormatError(lineNumber, "a value appears before the first section.");
            return false;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
            error = invalidFormatError(lineNumber, "expected 'key = value'.");
            return false;
        }
        const std::string_view key = Detail::trim(line.substr(0, equals));
        const std::string_view valueText = Detail::trim(line.substr(equals + 1));
        if (!Detail::validName(key)) {
            error = invalidFormatError(lineNumber, "invalid key.");
            return false;
        }
        const auto sectionIt = document.find(currentSection);
        Section& entries = sectionIt->second;
        if (entries.find(std::string(key)) != entries.end()) {
            error = invalidFormatError(lineNumber, "duplicate key: " + std::string(key) + ".");
            return false;
        }
        Value value;
        if (!parseValue(valueText, value)) {
            error = invalidFormatError(lineNumber,
                "invalid value for key " + std::string(key) + ".");
            return false;
        }
        entries.emplace(std::string(key), std::move(value));
    }

    if (!hasHeader) {
        error = invalidFormatError(lineNumber + 1, "missing the 'neuexp-data <version>' header.");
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
        const std::string reason = code.message();
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        error = {StorageErrorCode::Io,
            "Cannot replace the data file " + path.u8string() + ": " + reason};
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

bool DataFile::readNumber(std::string_view section, std::string_view key, double& value,
    double minimum, double maximum, StorageError& error) const
{
    double number = value;
    const ValueStatus status = readNumber(section, key, number);
    if (status == ValueStatus::Missing) {
        error = {};
        return true;
    }
    if (status == ValueStatus::WrongType) {
        error = invalidValueError(section, key);
        return false;
    }
    value = std::clamp(number, minimum, maximum);
    error = {};
    return true;
}

bool DataFile::readInteger(std::string_view section, std::string_view key, int& value,
    int minimum, int maximum, StorageError& error) const
{
    double number = static_cast<double>(value);
    const ValueStatus status = readNumber(section, key, number);
    if (status == ValueStatus::Missing) {
        error = {};
        return true;
    }
    if (status == ValueStatus::WrongType || std::floor(number) != number) {
        error = invalidValueError(section, key);
        return false;
    }
    value = static_cast<int>(std::clamp(number, static_cast<double>(minimum),
        static_cast<double>(maximum)));
    error = {};
    return true;
}

bool DataFile::readText(std::string_view section, std::string_view key, std::string& value,
    StorageError& error) const
{
    std::string text = value;
    const ValueStatus status = readText(section, key, text);
    if (status == ValueStatus::Missing) {
        error = {};
        return true;
    }
    if (status == ValueStatus::WrongType) {
        error = invalidValueError(section, key);
        return false;
    }
    value = std::move(text);
    error = {};
    return true;
}

bool DataFile::readFlag(std::string_view section, std::string_view key, bool& value,
    StorageError& error) const
{
    bool flag = value;
    const ValueStatus status = readFlag(section, key, flag);
    if (status == ValueStatus::Missing) {
        error = {};
        return true;
    }
    if (status == ValueStatus::WrongType) {
        error = invalidValueError(section, key);
        return false;
    }
    value = flag;
    error = {};
    return true;
}

bool DataFile::setNumber(std::string_view section, std::string_view key, double value)
{
    if (!std::isfinite(value) || !Detail::validName(section) || !Detail::validName(key)) {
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
    if (!Detail::validName(section) || !Detail::validName(key)) {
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
    if (!Detail::validName(section) || !Detail::validName(key)) {
        return false;
    }
    Value entry;
    entry.type = ValueType::Flag;
    entry.flag = value;
    sections[std::string(section)][std::string(key)] = std::move(entry);
    return true;
}
}
