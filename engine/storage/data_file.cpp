#include "data_file.h"

#include <cmath>
#include <cstddef>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <locale>
#include <sstream>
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
    if (first == std::string_view::npos)
    {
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

bool hexDigit(char symbol, int& value)
{
    if (symbol >= '0' && symbol <= '9')
    {
        value = symbol - '0';
        return true;
    }
    if (symbol >= 'a' && symbol <= 'f')
    {
        value = symbol - 'a' + 10;
        return true;
    }
    if (symbol >= 'A' && symbol <= 'F')
    {
        value = symbol - 'A' + 10;
        return true;
    }
    return false;
}

// Кратчайшее представление, которое читается обратно без потери значения.
// При равной длине предпочитается запись без экспоненты.
std::string formatNumber(double value)
{
    if (value == 0)
    {
        return "0";
    }
    std::string best;
    for (int precision = 1; precision <= std::numeric_limits<double>::max_digits10;
        ++precision)
    {
        std::ostringstream output;
        output.imbue(std::locale::classic());
        output << std::setprecision(precision) << value;
        const std::string candidate = output.str();

        std::istringstream input(candidate);
        input.imbue(std::locale::classic());
        double parsed = 0;
        input >> parsed;
        if (!input || parsed != value)
        {
            continue;
        }

        const bool shorter = best.empty() || candidate.size() < best.size();
        const bool sameLengthWithoutExponent = candidate.size() == best.size()
            && candidate.find_first_of("eE") == std::string::npos
            && best.find_first_of("eE") != std::string::npos;
        if (shorter || sameLengthWithoutExponent)
        {
            best = candidate;
        }
    }
    return best;
}

void appendText(std::string& result, std::string_view text)
{
    constexpr char HexDigits[] = "0123456789ABCDEF";
    result += '"';
    for (const char symbol : text)
    {
        const unsigned char byte = static_cast<unsigned char>(symbol);
        switch (symbol)
        {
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
            if (byte < 0x20 || byte == 0x7F)
            {
                result += "\\x";
                result += HexDigits[byte >> 4];
                result += HexDigits[byte & 0x0F];
            }
            else
            {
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
    if (name.empty())
    {
        return false;
    }
    for (const char symbol : name)
    {
        const bool letter = (symbol >= 'A' && symbol <= 'Z')
            || (symbol >= 'a' && symbol <= 'z');
        const bool digit = symbol >= '0' && symbol <= '9';
        if (!letter && !digit && symbol != '_' && symbol != '-')
        {
            return false;
        }
    }
    return true;
}

bool DataFile::parseNumber(std::string_view text, double& result)
{
    if (text.empty())
    {
        return false;
    }
    std::size_t index = 0;
    if (text[index] == '+' || text[index] == '-')
    {
        ++index;
    }
    bool digits = false;
    while (index < text.size() && text[index] >= '0' && text[index] <= '9')
    {
        digits = true;
        ++index;
    }
    if (index < text.size() && text[index] == '.')
    {
        ++index;
        while (index < text.size() && text[index] >= '0' && text[index] <= '9')
        {
            digits = true;
            ++index;
        }
    }
    if (!digits)
    {
        return false;
    }
    if (index < text.size() && (text[index] == 'e' || text[index] == 'E'))
    {
        ++index;
        if (index < text.size() && (text[index] == '+' || text[index] == '-'))
        {
            ++index;
        }
        bool exponentDigits = false;
        while (index < text.size() && text[index] >= '0' && text[index] <= '9')
        {
            exponentDigits = true;
            ++index;
        }
        if (!exponentDigits)
        {
            return false;
        }
    }
    if (index != text.size())
    {
        return false;
    }

    std::istringstream input{std::string(text)};
    input.imbue(std::locale::classic());
    double value = 0;
    input >> value;
    if (!input || !std::isfinite(value))
    {
        return false;
    }
    input >> std::ws;
    if (!input.eof())
    {
        return false;
    }
    result = value;
    return true;
}

bool DataFile::parseString(std::string_view text, std::string& result)
{
    if (text.size() < 2 || text.front() != '"')
    {
        return false;
    }
    std::string output;
    for (std::size_t index = 1; index < text.size(); ++index)
    {
        const char symbol = text[index];
        if (symbol == '"')
        {
            if (index + 1 != text.size())
            {
                return false;
            }
            result = std::move(output);
            return true;
        }
        if (symbol == '\\')
        {
            if (index + 1 >= text.size())
            {
                return false;
            }
            const char escape = text[++index];
            switch (escape)
            {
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
            case 'x':
            {
                if (index + 2 >= text.size())
                {
                    return false;
                }
                int high = 0;
                int low = 0;
                if (!hexDigit(text[index + 1], high) || !hexDigit(text[index + 2], low))
                {
                    return false;
                }
                output.push_back(static_cast<char>((high << 4) | low));
                index += 2;
                break;
            }
            default:
                return false;
            }
            continue;
        }
        const unsigned char byte = static_cast<unsigned char>(symbol);
        if (byte < 0x20 || byte == 0x7F)
        {
            return false;
        }
        output.push_back(symbol);
    }
    return false;
}

bool DataFile::parseValue(std::string_view text, Value& result)
{
    if (text.empty())
    {
        return false;
    }
    if (text.front() == '"')
    {
        std::string value;
        if (!parseString(text, value))
        {
            return false;
        }
        result = Value{};
        result.type = ValueType::Text;
        result.text = std::move(value);
        return true;
    }
    if (text == "true" || text == "false")
    {
        result = Value{};
        result.type = ValueType::Flag;
        result.flag = text == "true";
        return true;
    }
    double number = 0;
    if (!parseNumber(text, number))
    {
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
        && static_cast<unsigned char>(text[2]) == 0xBF)
    {
        text.remove_prefix(3);
    }

    Document document;
    std::string currentSection;
    bool hasSection = false;
    bool hasHeader = false;
    std::size_t start = 0;
    int lineNumber = 0;
    while (start < text.size())
    {
        ++lineNumber;
        std::size_t end = start;
        while (end < text.size() && text[end] != '\n' && text[end] != '\r')
        {
            ++end;
        }
        const std::string_view raw = text.substr(start, end - start);
        if (end < text.size())
        {
            if (text[end] == '\r' && end + 1 < text.size() && text[end + 1] == '\n')
            {
                end += 2;
            }
            else
            {
                ++end;
            }
        }
        start = end;

        const std::string_view line = trim(raw);
        if (line.empty())
        {
            continue;
        }

        if (!hasHeader)
        {
            const std::size_t space = line.find_first_of(" \t");
            if (space == std::string_view::npos || line.substr(0, space) != HeaderName)
            {
                error = invalidFormat(lineNumber,
                    "expected the 'neuexp-data <version>' header.");
                return false;
            }
            const std::string_view versionText = trim(line.substr(space));
            int version = 0;
            bool digits = false;
            for (const char symbol : versionText)
            {
                if (symbol < '0' || symbol > '9')
                {
                    error = invalidFormat(lineNumber, "invalid format version.");
                    return false;
                }
                if (version > (std::numeric_limits<int>::max() - (symbol - '0')) / 10)
                {
                    error = invalidFormat(lineNumber, "invalid format version.");
                    return false;
                }
                version = version * 10 + (symbol - '0');
                digits = true;
            }
            if (!digits)
            {
                error = invalidFormat(lineNumber, "invalid format version.");
                return false;
            }
            if (version != FormatVersion)
            {
                error = {StorageErrorCode::UnsupportedVersion,
                    "Line " + std::to_string(lineNumber) + ": unsupported format version "
                        + std::to_string(version) + "; expected "
                        + std::to_string(FormatVersion) + "."};
                return false;
            }
            hasHeader = true;
            continue;
        }

        if (line.front() == '[')
        {
            if (line.size() < 3 || line.back() != ']')
            {
                error = invalidFormat(lineNumber, "invalid section header.");
                return false;
            }
            const std::string_view name = line.substr(1, line.size() - 2);
            if (!validName(name))
            {
                error = invalidFormat(lineNumber, "invalid section name.");
                return false;
            }
            currentSection = std::string(name);
            if (document.find(currentSection) != document.end())
            {
                error = invalidFormat(lineNumber, "duplicate section: " + currentSection + ".");
                return false;
            }
            document.emplace(currentSection, Section{});
            hasSection = true;
            continue;
        }

        if (!hasSection)
        {
            error = invalidFormat(lineNumber, "a value appears before the first section.");
            return false;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos)
        {
            error = invalidFormat(lineNumber, "expected 'key = value'.");
            return false;
        }
        const std::string_view key = trim(line.substr(0, equals));
        const std::string_view valueText = trim(line.substr(equals + 1));
        if (!validName(key))
        {
            error = invalidFormat(lineNumber, "invalid key.");
            return false;
        }
        const auto sectionIt = document.find(currentSection);
        Section& entries = sectionIt->second;
        if (entries.find(std::string(key)) != entries.end())
        {
            error = invalidFormat(lineNumber, "duplicate key: " + std::string(key) + ".");
            return false;
        }
        Value value;
        if (!parseValue(valueText, value))
        {
            error = invalidFormat(lineNumber, "invalid value for key " + std::string(key) + ".");
            return false;
        }
        entries.emplace(std::string(key), std::move(value));
    }

    if (!hasHeader)
    {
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
    if (!parseDocument(text, parsed, error))
    {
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
    for (const auto& [name, entries] : sections)
    {
        result += '[';
        result += name;
        result += "]\n";
        for (const auto& [key, value] : entries)
        {
            result += key;
            result += " = ";
            switch (value.type)
            {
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
    if (path.empty() || !path.is_absolute())
    {
        error = {StorageErrorCode::InvalidPath, "The data file path must be absolute."};
        return false;
    }

    std::error_code code;
    const bool exists = std::filesystem::exists(path, code);
    if (code)
    {
        error = {StorageErrorCode::Io,
            "Cannot check the data file " + path.u8string() + ": " + code.message()};
        return false;
    }
    if (!exists)
    {
        sections.clear();
        error = {};
        return true;
    }
    const bool directory = std::filesystem::is_directory(path, code);
    if (code)
    {
        error = {StorageErrorCode::Io,
            "Cannot inspect the data file " + path.u8string() + ": " + code.message()};
        return false;
    }
    if (directory)
    {
        error = {StorageErrorCode::Io, "The data file path is a directory: " + path.u8string()};
        return false;
    }

    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        error = {StorageErrorCode::Io, "Cannot open the data file: " + path.u8string()};
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());
    if (input.bad())
    {
        error = {StorageErrorCode::Io, "Cannot read the data file: " + path.u8string()};
        return false;
    }

    DataFile candidate;
    if (!candidate.parse(text, error))
    {
        return false;
    }
    sections = std::move(candidate.sections);
    error = {};
    return true;
}

bool DataFile::save(const std::filesystem::path& path, StorageError& error) const
{
    if (path.empty() || !path.is_absolute() || path.filename().empty())
    {
        error = {StorageErrorCode::InvalidPath,
            "The data file path must be absolute and name a file."};
        return false;
    }

    std::error_code code;
    const std::filesystem::path parent = path.parent_path();
    if (!parent.empty())
    {
        std::filesystem::create_directories(parent, code);
        if (code)
        {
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
        if (!output)
        {
            error = {StorageErrorCode::Io,
                "Cannot write the temporary data file: " + temporary.u8string()};
            return false;
        }
        output.write(text.data(), static_cast<std::streamsize>(text.size()));
        output.close();
        if (!output)
        {
            std::filesystem::remove(temporary, code);
            error = {StorageErrorCode::Io,
                "Cannot write the temporary data file: " + temporary.u8string()};
            return false;
        }
    }

    std::filesystem::rename(temporary, path, code);
    if (code)
    {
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
    if (sectionIt == sections.end())
    {
        return nullptr;
    }
    const auto valueIt = sectionIt->second.find(std::string(key));
    if (valueIt == sectionIt->second.end())
    {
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
    if (entry == nullptr)
    {
        return ValueStatus::Missing;
    }
    if (entry->type != ValueType::Number)
    {
        return ValueStatus::WrongType;
    }
    value = entry->number;
    return ValueStatus::Ok;
}

ValueStatus DataFile::readText(std::string_view section, std::string_view key,
    std::string& value) const
{
    const Value* entry = find(section, key);
    if (entry == nullptr)
    {
        return ValueStatus::Missing;
    }
    if (entry->type != ValueType::Text)
    {
        return ValueStatus::WrongType;
    }
    value = entry->text;
    return ValueStatus::Ok;
}

ValueStatus DataFile::readFlag(std::string_view section, std::string_view key, bool& value) const
{
    const Value* entry = find(section, key);
    if (entry == nullptr)
    {
        return ValueStatus::Missing;
    }
    if (entry->type != ValueType::Flag)
    {
        return ValueStatus::WrongType;
    }
    value = entry->flag;
    return ValueStatus::Ok;
}

bool DataFile::setNumber(std::string_view section, std::string_view key, double value)
{
    if (!std::isfinite(value) || !validName(section) || !validName(key))
    {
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
    if (!validName(section) || !validName(key))
    {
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
    if (!validName(section) || !validName(key))
    {
        return false;
    }
    Value entry;
    entry.type = ValueType::Flag;
    entry.flag = value;
    sections[std::string(section)][std::string(key)] = std::move(entry);
    return true;
}
}
