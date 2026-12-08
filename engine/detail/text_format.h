#pragma once

#include "storage/storage_error.h"

#include <string>
#include <string_view>

namespace NeuexpEngine::Detail
{
// Общие правила текстовых файлов движка: UTF-8 с необязательным BOM,
// переводы строк LF, CRLF и CR, имена из ASCII-букв, цифр, '_' и '-',
// строки в кавычках с экранированием \\, \", \n, \r, \t и \xHH.
// Владельцы формата задают только свои правила строк, секций и ключей.

// Обрезает пробелы и табуляции с обоих концов.
std::string_view trim(std::string_view text);

// Имя из ASCII-букв, цифр, '_' и '-'.
bool validName(std::string_view name);

// Строка в кавычках с экранированием \\, \", \n, \r, \t и \xHH.
// При ошибке result не меняется.
bool parseQuotedString(std::string_view text, std::string& result);

// Построчное чтение текста. BOM в начале пропускается, завершающий перевод
// строки в результат не входит.
class LineReader
{
public:
    explicit LineReader(std::string_view text);

    bool next(std::string_view& line);

private:
    std::string_view rest;
};

// Проверяет строку заголовка "name version" и поддерживаемую версию формата.
// При ошибке заполняет error с номером строки.
bool parseHeader(std::string_view line, std::string_view name, int formatVersion,
    int lineNumber, StorageError& error);
}
