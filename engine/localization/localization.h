#pragma once

#include "storage/storage_error.h"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace NeuexpEngine
{
// Таблица переводов в UTF-8. Формат: заголовок "neuexp-lang 1", секции [name],
// ключи секции и под каждым ключом строки "код = \"текст\"", поэтому все
// переводы одного ключа расположены рядом. Полное имя ключа — "секция.ключ".
// Комментарии — строки, начинающиеся с '#'. Строки используют то же
// экранирование, что DataFile. Дубликаты секций, ключей и языков одного ключа
// отклоняются.
class Localization
{
public:
    static constexpr int FormatVersion = 1;

    // Ошибка не изменяет таблицу и выбранные языки.
    bool parse(std::string_view text, StorageError& error);
    // Путь должен быть абсолютным. Отсутствующий файл — ошибка Io.
    // Ошибка не изменяет таблицу и выбранные языки.
    bool load(const std::filesystem::path& path, StorageError& error);

    bool hasLanguage(std::string_view code) const;
    bool hasKey(std::string_view key) const;
    // false — язык отсутствует в загруженной таблице; выбор не меняется.
    bool setLanguage(std::string_view code);
    bool setFallbackLanguage(std::string_view code);

    // Пустая строка означает, что язык не выбран.
    const std::string& language() const;
    const std::string& fallbackLanguage() const;

    // Текущий язык → запасной → сам ключ.
    std::string text(std::string_view key) const;
    // Указанный язык → запасной → сам ключ.
    std::string text(std::string_view key, std::string_view code) const;
    // Полные имена ключей языка по алфавиту; пусто для неизвестного языка.
    std::vector<std::string> keys(std::string_view code) const;

private:
    using Table = std::map<std::string, std::string>;

    static bool parseTable(std::string_view text, std::map<std::string, Table>& result,
        StorageError& error);
    const std::string* find(std::string_view key, std::string_view code) const;

    std::map<std::string, Table> languages;
    std::string current;
    std::string fallback;
};
}
