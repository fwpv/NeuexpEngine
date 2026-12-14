#pragma once

#include "storage_error.h"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace NeuexpEngine
{
enum class ValueStatus
{
    Missing,
    Ok,
    WrongType
};

// Версионируемый текстовый документ для настроек и сохранений.
// Формат: заголовок "neuexp-data 1", секции [name] и строки key = value.
// Значение — число, true/false или строка в кавычках с экранированием.
// Файл в UTF-8, переводы строк LF, CRLF и CR допустимы при чтении;
// запись всегда использует LF. Имена секций и ключей состоят из ASCII-букв,
// цифр, '_' и '-'. Дубликаты секций и ключей отклоняются.
// Неизвестные секции и ключи сохраняются при повторной записи.
class DataFile
{
public:
    static constexpr int FormatVersion = 1;

    // Ошибка не изменяет документ. Пустой текст и отсутствие заголовка — ошибка.
    bool parse(std::string_view text, StorageError& error);
    // Детерминированный текст: секции и ключи по алфавиту, LF, завершающий перевод.
    std::string serialize() const;
    // Путь должен быть абсолютным. Отсутствующий файл даёт пустой документ без ошибки.
    // Ошибка чтения или разбора не изменяет документ.
    bool load(const std::filesystem::path& path, StorageError& error);
    // Путь должен быть абсолютным. Создаёт каталоги, пишет временный файл рядом
    // и заменяет им целевой; при ошибке исходный файл остаётся прежним.
    bool save(const std::filesystem::path& path, StorageError& error) const;

    bool has(std::string_view section, std::string_view key) const;
    // При Missing и WrongType значение не меняется.
    ValueStatus readNumber(std::string_view section, std::string_view key, double& value) const;
    ValueStatus readText(std::string_view section, std::string_view key, std::string& value) const;
    ValueStatus readFlag(std::string_view section, std::string_view key, bool& value) const;
    // Читает значение, если ключ присутствует; отсутствие ключа оставляет value и возвращает true.
    // При ошибке типа или недопустимом значении возвращает false, заполняет error и не меняет value.
    // Числа вне диапазона ограничиваются; minimum <= maximum, границы конечны. При успехе error очищается.
    bool readNumber(std::string_view section, std::string_view key, double& value,
        double minimum, double maximum, StorageError& error) const;
    // Целое число: дробное значение отклоняется, значение вне диапазона ограничивается.
    bool readInteger(std::string_view section, std::string_view key, int& value,
        int minimum, int maximum, StorageError& error) const;
    bool readText(std::string_view section, std::string_view key, std::string& value,
        StorageError& error) const;
    bool readFlag(std::string_view section, std::string_view key, bool& value,
        StorageError& error) const;

    // false — недопустимое имя секции или ключа, а для setNumber ещё и не конечное
    // значение; документ при этом не меняется.
    bool setNumber(std::string_view section, std::string_view key, double value);
    bool setText(std::string_view section, std::string_view key, std::string_view value);
    bool setFlag(std::string_view section, std::string_view key, bool value);

private:
    enum class ValueType
    {
        Number,
        Text,
        Flag
    };

    struct Value
    {
        ValueType type = ValueType::Number;
        double number = 0;
        bool flag = false;
        std::string text;
    };

    using Section = std::map<std::string, Value>;
    using Document = std::map<std::string, Section>;

    static bool parseDocument(std::string_view text, Document& result, StorageError& error);
    static bool parseValue(std::string_view text, Value& result);
    static bool parseNumber(std::string_view text, double& result);
    const Value* find(std::string_view section, std::string_view key) const;

    Document sections;
};
}
