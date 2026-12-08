#pragma once

#include <charconv>
#include <cstddef>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace NeuexpEngine::Detail
{
// Обрезает пробелы и табуляции с обоих концов.
inline std::string_view trim(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

// Имя из ASCII-букв, цифр, '_' и '-'.
inline bool validName(std::string_view name)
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

// Строка в кавычках с экранированием \\, \", \n, \r, \t и \xHH.
// При ошибке result не меняется.
inline bool parseQuotedString(std::string_view text, std::string& result)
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
}
