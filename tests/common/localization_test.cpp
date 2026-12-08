#include "localization/localization.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace
{
using namespace NeuexpEngine;

const char ValidTable[] =
    u8"\xEF\xBB\xBF"
    u8"neuexp-lang 1\r\n"
    u8"# Главное меню\r\n"
    u8"[menu]\r\n"
    u8"title\r\n"
    u8"    ru = \"ОРБИТА / МЕНЮ\"\r\n"
    u8"    en = \"ORBITAL / MENU\"\r\n"
    u8"start\r\n"
    u8"    ru = \"Начать\"\r\n"
    u8"    en = \"Start\"\r\n"
    u8"\r\n"
    u8"[message]\r\n"
    u8"quoted\r\n"
    u8"    ru = \"Кавычка \\\" и слэш \\\\, перевод\\nстроки\"\r\n"
    u8"    en = \"Quote \\\" and slash \\\\, newline\\nline\"\r\n"
    u8"    # комментарий внутри ключа\r\n"
    u8"control\r\n"
    u8"    ru = \"\\x01\\tконец\"\r\n"
    u8"    en = \"\\x01\\tend\"\r\n"
    u8"empty\r\n"
    u8"    ru = \"\"\r\n"
    u8"    en = \"\"\r\n"
    u8"emoji\r\n"
    u8"    ru = \"привет 😀\"\r\n"
    u8"    en = \"hello 😀\"\r\n";

const char SeedTable[] =
    u8"neuexp-lang 1\n"
    u8"[menu]\n"
    u8"title\n"
    u8"    ru = \"ОРБИТА / МЕНЮ\"\n"
    u8"    en = \"ORBITAL / MENU\"\n";

void require(bool condition, const std::string& message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void writeBinary(const std::filesystem::path& path, std::string_view text)
{
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(text.data(), static_cast<std::streamsize>(text.size()));
    require(static_cast<bool>(output), "Cannot write a test file.");
}

std::string readBinary(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    require(static_cast<bool>(input), "Cannot read a test file.");
    return std::string((std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());
}

void seed(Localization& localization)
{
    StorageError error;
    require(localization.parse(SeedTable, error), error.message);
    require(localization.setLanguage("ru"), "Cannot select the seed language.");
    require(localization.setFallbackLanguage("en"), "Cannot select the seed fallback.");
}

void expectInvalid(const std::string& text, StorageErrorCode code, const std::string& label)
{
    Localization localization;
    seed(localization);
    const std::string before = localization.text("menu.title");
    StorageError error;
    const bool success = localization.parse(text, error);
    require(!success, "Invalid table accepted: " + label);
    require(error.code == code, "Wrong error code for " + label + ": " + error.message);
    require(!error.message.empty(), "Empty error message: " + label);
    require(localization.text("menu.title") == before,
        "A failed parse changed the table: " + label);
    require(localization.language() == "ru",
        "A failed parse changed the language: " + label);
    require(localization.fallbackLanguage() == "en",
        "A failed parse changed the fallback language: " + label);
}

void checkParsing()
{
    Localization localization;
    StorageError error;
    require(localization.parse(ValidTable, error), error.message);

    require(localization.hasLanguage("ru") && localization.hasLanguage("en"),
        "A loaded language is missing.");
    require(!localization.hasLanguage("de") && !localization.hasLanguage(""),
        "An unknown language is reported as loaded.");
    require(localization.hasKey("menu.title") && localization.hasKey("menu.start"),
        "A loaded key is missing.");
    require(!localization.hasKey("title") && !localization.hasKey("menu.missing"),
        "An unknown key is reported as loaded.");
    require(localization.language().empty() && localization.fallbackLanguage().empty(),
        "A fresh table has a selected language.");

    require(localization.setLanguage("ru"), "Cannot select ru.");
    require(localization.setFallbackLanguage("en"), "Cannot select the en fallback.");
    require(localization.language() == "ru", "The current language was not stored.");
    require(localization.fallbackLanguage() == "en", "The fallback language was not stored.");

    const std::string quoted = u8"Кавычка \" и слэш \\, перевод\nстроки";
    std::string control = u8"";
    control += '\x01';
    control += '\t';
    control += u8"конец";

    require(localization.text("menu.title") == u8"ОРБИТА / МЕНЮ", "The ru title was not read.");
    require(localization.text("menu.start") == u8"Начать", "The ru start was not read.");
    require(localization.text("message.quoted") == quoted, "The escaped text was decoded incorrectly.");
    require(localization.text("message.control") == control, "A control escape was decoded incorrectly.");
    require(localization.text("message.empty").empty(), "An empty translation was not read.");
    require(localization.text("message.emoji") == u8"привет 😀", "UTF-8 was not preserved.");

    require(localization.text("menu.title", "en") == "ORBITAL / MENU",
        "The en title was not read by code.");
    require(localization.text("menu.start", "en") == "Start",
        "The en start was not read by code.");
    require(localization.text("menu.title", "de") == "ORBITAL / MENU",
        "An unknown code did not use the fallback.");
    require(localization.text("menu.missing") == "menu.missing",
        "A missing key did not return the key.");
    require(localization.text("menu.missing", "en") == "menu.missing",
        "A missing key with a code did not return the key.");

    require(localization.setLanguage("en"), "Cannot switch to en.");
    require(localization.text("menu.title") == "ORBITAL / MENU", "The language did not switch.");
    require(localization.text("menu.start", "ru") == u8"Начать",
        "The ru text was not read after switching.");

    require(!localization.setLanguage("de"), "An unknown language was selected.");
    require(localization.language() == "en", "A rejected language changed the selection.");
    require(!localization.setFallbackLanguage("de"), "An unknown fallback was selected.");
    require(localization.fallbackLanguage() == "en", "A rejected fallback changed the selection.");

    const std::vector<std::string> ruKeys = localization.keys("ru");
    const std::vector<std::string> enKeys = localization.keys("en");
    const std::vector<std::string> expected = {"menu.start", "menu.title", "message.control",
        "message.emoji", "message.empty", "message.quoted"};
    require(ruKeys == expected, "The ru key list is wrong.");
    require(enKeys == expected, "The en key list differs from ru.");
    require(localization.keys("de").empty(), "An unknown language has keys.");
}

void checkFallback()
{
    const std::string table =
        u8"neuexp-lang 1\n"
        u8"[menu]\n"
        u8"title\n"
        u8"    en = \"Title\"\n"
        u8"    ru = \"Заголовок\"\n"
        u8"onlyEnglish\n"
        u8"    en = \"Only English\"\n";

    Localization localization;
    StorageError error;
    require(localization.parse(table, error), error.message);
    require(localization.setLanguage("ru"), "Cannot select ru.");
    require(localization.setFallbackLanguage("en"), "Cannot select the en fallback.");
    require(localization.text("menu.title") == u8"Заголовок", "The ru text was not preferred.");
    require(localization.text("menu.onlyEnglish") == "Only English",
        "A missing ru key did not use the fallback.");
    require(localization.text("menu.onlyEnglish", "ru") == "Only English",
        "A missing ru text did not use the fallback by code.");
    require(localization.text("menu.onlyEnglish", "en") == "Only English",
        "The en text was not read by code.");
    require(localization.text("missing.key") == "missing.key",
        "A missing key did not return the key.");

    Localization noFallback;
    require(noFallback.parse(table, error), error.message);
    require(noFallback.setLanguage("ru"), "Cannot select ru.");
    require(noFallback.text("menu.onlyEnglish") == "menu.onlyEnglish",
        "A missing key without fallback did not return the key.");
    require(noFallback.text("menu.title") == u8"Заголовок",
        "A present key without fallback was not found.");

    Localization fallbackOnly;
    require(fallbackOnly.parse(table, error), error.message);
    require(fallbackOnly.setFallbackLanguage("en"), "Cannot select the en fallback.");
    require(fallbackOnly.language().empty(), "The current language was set unexpectedly.");
    require(fallbackOnly.text("menu.onlyEnglish") == "Only English",
        "The fallback language was not used without a current language.");
}

void checkSelectionAfterParse()
{
    Localization localization;
    StorageError error;
    require(localization.parse(SeedTable, error), error.message);
    require(localization.setLanguage("ru"), "Cannot select ru.");
    require(localization.setFallbackLanguage("en"), "Cannot select the en fallback.");

    const std::string englishOnly =
        u8"neuexp-lang 1\n"
        u8"[menu]\n"
        u8"title\n"
        u8"    en = \"Title\"\n";
    require(localization.parse(englishOnly, error), error.message);
    require(localization.language().empty(),
        "A current language absent from the new table was kept.");
    require(localization.fallbackLanguage() == "en",
        "A fallback language present in the new table was cleared.");
    require(localization.text("menu.title") == "Title",
        "The fallback was not used after the current language vanished.");

    const std::string empty =
        u8"neuexp-lang 1\n";
    require(localization.parse(empty, error), error.message);
    require(localization.fallbackLanguage().empty(),
        "A fallback language absent from the new table was kept.");
    require(localization.text("menu.title") == "menu.title",
        "An empty table did not return the key.");
}

void checkInvalidTables()
{
    expectInvalid("", StorageErrorCode::InvalidFormat, "empty table");
    expectInvalid("\n\n", StorageErrorCode::InvalidFormat, "blank table");
    expectInvalid("neuexp-lang 2\n", StorageErrorCode::UnsupportedVersion, "future version");
    expectInvalid("neuexp-lang\n", StorageErrorCode::InvalidFormat, "missing version");
    expectInvalid("neuexp-lang x\n", StorageErrorCode::InvalidFormat, "non-numeric version");
    expectInvalid("neuexp-lang 1 extra\n", StorageErrorCode::InvalidFormat, "extra header text");
    expectInvalid("[menu]\n", StorageErrorCode::InvalidFormat, "missing header");
    expectInvalid("neuexp-lang 1\nkey\n", StorageErrorCode::InvalidFormat,
        "key before section");
    expectInvalid("neuexp-lang 1\n[menu]\ntitle\n", StorageErrorCode::InvalidFormat,
        "key without translations");
    expectInvalid("neuexp-lang 1\n[menu]\ntitle\n    ru = \"x\"\ntitle\n",
        StorageErrorCode::InvalidFormat, "duplicate key");
    expectInvalid("neuexp-lang 1\n[menu]\ntitle\n    ru = \"x\"\n    ru = \"y\"\n",
        StorageErrorCode::InvalidFormat, "duplicate translation");
    expectInvalid("neuexp-lang 1\n[menu]\ntitle\n    ru = \"x\"\n[menu]\n",
        StorageErrorCode::InvalidFormat, "duplicate section");
    expectInvalid("neuexp-lang 1\n[menu]\n    ru = \"x\"\n", StorageErrorCode::InvalidFormat,
        "translation before key");
    expectInvalid("neuexp-lang 1\n    ru = \"x\"\n", StorageErrorCode::InvalidFormat,
        "translation before section");
    expectInvalid("neuexp-lang 1\n[]\n", StorageErrorCode::InvalidFormat, "empty section");
    expectInvalid("neuexp-lang 1\n[menu\n", StorageErrorCode::InvalidFormat,
        "unterminated section");
    expectInvalid("neuexp-lang 1\n[me nu]\n", StorageErrorCode::InvalidFormat,
        "section with space");
    expectInvalid("neuexp-lang 1\n[a]\nbad key\n    ru = \"x\"\n",
        StorageErrorCode::InvalidFormat, "key with space");
    expectInvalid("neuexp-lang 1\n[a]\ntitle\n    r u = \"x\"\n",
        StorageErrorCode::InvalidFormat, "code with space");
    expectInvalid("neuexp-lang 1\n[a]\ntitle\n    ru = x\n", StorageErrorCode::InvalidFormat,
        "unquoted text");
    expectInvalid("neuexp-lang 1\n[a]\ntitle\n    ru = \"x\n", StorageErrorCode::InvalidFormat,
        "unterminated string");
    expectInvalid("neuexp-lang 1\n[a]\ntitle\n    ru = \"bad\\q\"\n",
        StorageErrorCode::InvalidFormat, "unknown escape");
    expectInvalid("neuexp-lang 1\n[a]\ntitle\n    ru = \"bad\\x4\"\n",
        StorageErrorCode::InvalidFormat, "short hex escape");
    expectInvalid("neuexp-lang 1\n[a]\ntitle\n    ru = \"tab\there\"\n",
        StorageErrorCode::InvalidFormat, "raw control byte");
    expectInvalid("neuexp-lang 1\n[a]\ntitle\n    ru = \"x\" junk\n",
        StorageErrorCode::InvalidFormat, "text after string");
    expectInvalid("neuexp-lang 1\n[a]\nkey\n[b]\n", StorageErrorCode::InvalidFormat,
        "incomplete key before section");
}

class TempDirectory
{
public:
    TempDirectory()
    {
        std::error_code code;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        directory = std::filesystem::current_path()
            / ("neuexp_localization_test_" + std::to_string(stamp));
        std::filesystem::remove_all(directory, code);
        std::filesystem::create_directories(directory, code);
        require(!code, "Cannot create the temporary directory: " + code.message());
    }

    ~TempDirectory()
    {
        std::error_code code;
        std::filesystem::remove_all(directory, code);
    }

    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;

    const std::filesystem::path& path() const
    {
        return directory;
    }

private:
    std::filesystem::path directory;
};

void checkFiles()
{
    TempDirectory temporary;
    StorageError error;

    Localization localization;
    seed(localization);

    const std::filesystem::path missing = temporary.path() / "missing.lang";
    require(!localization.load(missing, error) && error.code == StorageErrorCode::Io,
        "A missing localization file was accepted.");
    require(localization.text("menu.title") == u8"ОРБИТА / МЕНЮ",
        "A failed load changed the table.");
    require(localization.language() == "ru", "A failed load changed the language.");

    require(!localization.load("relative.lang", error)
        && error.code == StorageErrorCode::InvalidPath, "A relative path was accepted.");
    require(!localization.load(temporary.path(), error) && error.code == StorageErrorCode::Io,
        "A directory was loaded as a localization file.");

    const std::filesystem::path target = temporary.path() / "ui.lang";
    writeBinary(target, ValidTable);
    Localization loaded;
    require(loaded.load(target, error), error.message);
    require(loaded.hasLanguage("ru") && loaded.hasLanguage("en"),
        "A saved table did not load both languages.");
    require(loaded.setLanguage("ru"), "Cannot select ru after loading.");
    require(loaded.text("menu.title") == u8"ОРБИТА / МЕНЮ",
        "A translation was not loaded from a file.");
    require(loaded.text("message.emoji") == u8"привет 😀",
        "UTF-8 was not preserved by file loading.");

    const std::filesystem::path corrupt = temporary.path() / "corrupt.lang";
    writeBinary(corrupt, "not a localization table");
    Localization current;
    seed(current);
    const std::string before = current.text("menu.title");
    require(!current.load(corrupt, error) && error.code == StorageErrorCode::InvalidFormat,
        "A corrupt localization file was accepted.");
    require(current.text("menu.title") == before, "A failed load changed the table.");
    require(current.language() == "ru", "A failed load changed the language.");

    const std::filesystem::path emptyFile = temporary.path() / "empty.lang";
    writeBinary(emptyFile, "");
    require(!current.load(emptyFile, error) && error.code == StorageErrorCode::InvalidFormat,
        "An empty localization file was accepted.");

    const std::filesystem::path noNewline = temporary.path() / "no_newline.lang";
    writeBinary(noNewline, "neuexp-lang 1\n[a]\ntitle\n    ru = \"x\"");
    Localization noNewlineLocalization;
    require(noNewlineLocalization.load(noNewline, error), error.message);
    require(noNewlineLocalization.setLanguage("ru"), "Cannot select ru.");
    require(noNewlineLocalization.text("a.title") == "x",
        "A file without a final newline was not read.");

    const std::filesystem::path crOnly = temporary.path() / "cr.lang";
    writeBinary(crOnly, "neuexp-lang 1\r[a]\rtitle\r    ru = \"x\"\r");
    Localization crLocalization;
    require(crLocalization.load(crOnly, error), error.message);
    require(crLocalization.setLanguage("ru"), "Cannot select ru.");
    require(crLocalization.text("a.title") == "x", "A CR-only file was not read.");

    const std::string bytes = readBinary(target);
    require(bytes == ValidTable, "The test file was changed by loading.");
}
}

int main()
{
    try {
        checkParsing();
        checkFallback();
        checkSelectionAfterParse();
        checkInvalidTables();
        checkFiles();
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
