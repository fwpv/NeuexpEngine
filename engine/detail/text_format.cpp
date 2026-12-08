#include "text_format.h"

#include <charconv>
#include <cstddef>
#include <system_error>
#include <utility>

namespace NeuexpEngine::Detail
{
std::string_view trim(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

bool validName(std::string_view name)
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

bool parseQuotedString(std::string_view text, std::string& result)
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

LineReader::LineReader(std::string_view text)
    : rest(text)
{
    if (rest.size() >= 3
        && static_cast<unsigned char>(rest[0]) == 0xEF
        && static_cast<unsigned char>(rest[1]) == 0xBB
        && static_cast<unsigned char>(rest[2]) == 0xBF) {
        rest.remove_prefix(3);
    }
}

bool LineReader::next(std::string_view& line)
{
    if (rest.empty()) {
        return false;
    }
    const std::size_t end = rest.find_first_of("\r\n");
    if (end == std::string_view::npos) {
        line = rest;
        rest = {};
        return true;
    }
    const char terminator = rest[end];
    line = rest.substr(0, end);
    std::size_t length = end + 1;
    if (terminator == '\r' && length < rest.size() && rest[length] == '\n') {
        ++length;
    }
    rest.remove_prefix(length);
    return true;
}

bool parseHeader(std::string_view line, std::string_view name, int formatVersion,
    int lineNumber, StorageError& error)
{
    const std::size_t space = line.find_first_of(" \t");
    if (space == std::string_view::npos || line.substr(0, space) != name) {
        error = invalidFormatError(lineNumber,
            "expected the '" + std::string(name) + " <version>' header.");
        return false;
    }
    const std::string_view versionText = trim(line.substr(space));
    unsigned int version = 0;
    const auto conversion = std::from_chars(versionText.data(),
        versionText.data() + versionText.size(), version);
    if (versionText.empty() || conversion.ec != std::errc()
        || conversion.ptr != versionText.data() + versionText.size()) {
        error = invalidFormatError(lineNumber, "invalid format version.");
        return false;
    }
    if (version != static_cast<unsigned int>(formatVersion)) {
        error = {StorageErrorCode::UnsupportedVersion,
            "Line " + std::to_string(lineNumber) + ": unsupported format version "
                + std::to_string(version) + "; expected "
                + std::to_string(formatVersion) + "."};
        return false;
    }
    return true;
}
}
