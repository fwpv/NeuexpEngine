#include "storage/data_file.h"
#include "temp_directory.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using namespace NeuexpEngine;

void require(bool condition, const std::string& message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void writeBinary(const std::filesystem::path& path, const std::string& text)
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

void expectInvalid(const std::string& text, StorageErrorCode code, const std::string& label)
{
    DataFile document;
    require(document.setNumber("keep", "value", 7), "Cannot seed a document.");
    const std::string before = document.serialize();
    StorageError error;
    const bool success = document.parse(text, error);
    require(!success, "Invalid document accepted: " + label);
    require(error.code == code, "Wrong error code for " + label + ": " + error.message);
    require(!error.message.empty(), "Empty error message: " + label);
    require(document.serialize() == before, "Document changed after failed parse: " + label);
}

void checkParsing()
{
    const std::string text =
        std::string("\xEF\xBB\xBF") +
        "neuexp-data 1\r\n"
        "[window]\r\n"
        "width = 900\r\n"
        "height = 600.5\r\n"
        "\r\n"
        "[settings]\n"
        "language = \"ru\"\n"
        "title = \"Пример \\\"кавычки\\\"\\n\\t\\\\ \\x01\"\n"
        "enabled = true\n"
        "disabled = false\n"
        "empty = \"\"\n";

    DataFile file;
    StorageError error;
    require(file.parse(text, error), error.message);

    double width = 0;
    double height = 0;
    require(file.readNumber("window", "width", width) == ValueStatus::Ok && width == 900,
        "The window width was not read.");
    require(file.readNumber("window", "height", height) == ValueStatus::Ok && height == 600.5,
        "The window height was not read.");

    std::string language;
    require(file.readText("settings", "language", language) == ValueStatus::Ok
        && language == "ru", "The language was not read.");

    const std::string expectedTitle = std::string(u8"Пример \"кавычки\"\n\t\\ ") + '\x01';
    std::string title;
    require(file.readText("settings", "title", title) == ValueStatus::Ok
        && title == expectedTitle, "The escaped string was decoded incorrectly.");

    bool enabled = false;
    bool disabled = true;
    require(file.readFlag("settings", "enabled", enabled) == ValueStatus::Ok && enabled,
        "The true flag was not read.");
    require(file.readFlag("settings", "disabled", disabled) == ValueStatus::Ok && !disabled,
        "The false flag was not read.");

    std::string empty = "old";
    require(file.readText("settings", "empty", empty) == ValueStatus::Ok && empty.empty(),
        "The empty string was not read.");

    double missing = 42;
    require(file.readNumber("window", "missing", missing) == ValueStatus::Missing && missing == 42,
        "A missing value was not reported.");
    std::string missingText = "old";
    require(file.readText("missing", "value", missingText) == ValueStatus::Missing
        && missingText == "old", "A missing section was not reported.");
    require(file.readNumber("settings", "language", missing) == ValueStatus::WrongType
        && missing == 42, "A wrong value type was not reported.");
    std::string wrongText = "old";
    require(file.readText("settings", "enabled", wrongText) == ValueStatus::WrongType
        && wrongText == "old", "A flag was accepted as text.");
    require(file.has("window", "width") && !file.has("window", "unknown"),
        "DataFile::has returned a wrong result.");
}

void checkRoundTrip()
{
    DataFile file;
    require(file.setNumber("b", "two", 2), "setNumber failed.");
    require(file.setNumber("a", "one", 1), "setNumber failed.");
    require(file.setText("a", "text", u8"привет\n\"x\""), "setText failed.");
    require(file.setFlag("a", "flag", true), "setFlag failed.");

    std::string expected = "neuexp-data 1\n"
        "[a]\n"
        "flag = true\n"
        "one = 1\n"
        "text = \"";
    expected += u8"привет";
    expected += "\\n\\\"x\\\"\"\n"
        "[b]\n"
        "two = 2\n";
    require(file.serialize() == expected, "Serialization is not deterministic.");

    DataFile parsed;
    StorageError error;
    require(parsed.parse(expected, error), error.message);
    require(parsed.serialize() == expected, "Serialization did not survive a round trip.");
    double number = 0;
    require(parsed.readNumber("b", "two", number) == ValueStatus::Ok && number == 2,
        "A number was lost in a round trip.");
}

void checkUnknownEntriesPreserved()
{
    const std::string text = "neuexp-data 1\n"
        "[section]\n"
        "known = 1\n"
        "future = \"text\"\n"
        "later = false\n";
    DataFile file;
    StorageError error;
    require(file.parse(text, error), error.message);
    require(file.setNumber("section", "known", 2), "setNumber failed.");
    const std::string serialized = file.serialize();
    require(serialized.find("known = 2\n") != std::string::npos,
        "A known value was not updated.");
    require(serialized.find("future = \"text\"\n") != std::string::npos,
        "An unknown text entry was dropped.");
    require(serialized.find("later = false\n") != std::string::npos,
        "An unknown flag entry was dropped.");
}

void checkStringEscaping()
{
    std::string value;
    for (int code = 0; code < 0x20; ++code) {
        value.push_back(static_cast<char>(code));
    }
    value.push_back(static_cast<char>(0x7F));
    value += u8" кавычка \" слэш \\, юникод: привет 😀";

    DataFile file;
    require(file.setText("text", "value", value), "setText failed.");
    const std::string serialized = file.serialize();
    require(serialized.find("\\x00") != std::string::npos, "NUL was not escaped.");
    require(serialized.find("\\x01") != std::string::npos, "A control byte was not escaped.");
    require(serialized.find("\\x7F") != std::string::npos, "DEL was not escaped.");
    require(serialized.find("\\n") != std::string::npos, "A newline was not escaped.");
    require(serialized.find("\\t") != std::string::npos, "A tab was not escaped.");
    require(serialized.find("\\\"") != std::string::npos, "A quote was not escaped.");
    require(serialized.find("\\\\") != std::string::npos, "A backslash was not escaped.");
    require(serialized.find(u8"привет") != std::string::npos, "UTF-8 was not preserved.");
    require(serialized.find(u8"😀") != std::string::npos, "A four-byte UTF-8 symbol was not preserved.");
    require(serialized.find('\x01') == std::string::npos, "A raw control byte was written.");
    require(serialized.find('\x7F') == std::string::npos, "A raw DEL byte was written.");

    DataFile parsed;
    StorageError error;
    require(parsed.parse(serialized, error), error.message);
    std::string decoded;
    require(parsed.readText("text", "value", decoded) == ValueStatus::Ok && decoded == value,
        "An escaped string did not survive a round trip.");
}

void checkNumbers()
{
    const std::vector<double> values = {0.0, 0.1, 900.0, -42.5, 1.0 / 3.0, 1e300, -1e-300,
        123456789012345.0};
    for (const double value : values) {
        DataFile file;
        require(file.setNumber("n", "value", value), "setNumber failed.");
        DataFile parsed;
        StorageError error;
        require(parsed.parse(file.serialize(), error), error.message);
        double result = 0;
        require(parsed.readNumber("n", "value", result) == ValueStatus::Ok && result == value,
            "A number did not survive a round trip.");
    }

    DataFile readable;
    require(readable.setNumber("n", "integer", 900), "setNumber failed.");
    require(readable.setNumber("n", "fraction", 0.1), "setNumber failed.");
    const std::string text = readable.serialize();
    require(text.find("integer = 900\n") != std::string::npos,
        "An integer was written in an unreadable form.");
    require(text.find("fraction = 0.1\n") != std::string::npos,
        "A fraction was written in an unreadable form.");

    DataFile form;
    StorageError error;
    require(form.parse("neuexp-data 1\n[n]\n"
        "a = +1.5\n"
        "b = 1e3\n"
        "c = .5\n"
        "d = -0\n", error), error.message);
    double value = 0;
    require(form.readNumber("n", "a", value) == ValueStatus::Ok && value == 1.5,
        "A signed number was not read.");
    require(form.readNumber("n", "b", value) == ValueStatus::Ok && value == 1000,
        "An exponent was not read.");
    require(form.readNumber("n", "c", value) == ValueStatus::Ok && value == 0.5,
        "A leading decimal point was not read.");
    require(form.readNumber("n", "d", value) == ValueStatus::Ok && value == 0,
        "A negative zero was not read.");

    DataFile finite;
    require(finite.setNumber("n", "value", 1), "setNumber failed.");
    const std::string before = finite.serialize();
    require(!finite.setNumber("n", "value", std::numeric_limits<double>::quiet_NaN()),
        "NaN was accepted.");
    require(!finite.setNumber("n", "value", std::numeric_limits<double>::infinity()),
        "Infinity was accepted.");
    require(finite.serialize() == before, "A rejected number changed the document.");
}

void checkValidatedReads()
{
    DataFile file;
    require(file.setNumber("n", "integer", 5), "setNumber failed.");
    require(file.setNumber("n", "fraction", 1.5), "setNumber failed.");
    require(file.setNumber("n", "large", 100), "setNumber failed.");
    require(file.setNumber("n", "negative", -100), "setNumber failed.");
    require(file.setText("n", "text", "value"), "setText failed.");
    require(file.setFlag("n", "flag", true), "setFlag failed.");
    require(file.setText("n", "empty", ""), "setText failed.");

    StorageError error{StorageErrorCode::Io, "stale"};
    int integer = 7;
    require(file.readInteger("n", "integer", integer, 0, 10, error) && integer == 5
        && error.code == StorageErrorCode::None && error.message.empty(),
        "A validated integer was not read or error was not cleared.");
    integer = 3;
    require(file.readInteger("n", "missing", integer, 0, 10, error) && integer == 3,
        "A missing integer changed the default.");
    require(file.readInteger("n", "large", integer, 0, 10, error) && integer == 10,
        "A large integer was not clamped.");
    require(file.readInteger("n", "negative", integer, 0, 10, error) && integer == 0,
        "A negative integer was not clamped.");
    integer = 4;
    require(!file.readInteger("n", "fraction", integer, 0, 10, error) && integer == 4
        && error.code == StorageErrorCode::InvalidFormat && !error.message.empty(),
        "A fractional integer was accepted or changed the output.");
    integer = 4;
    require(!file.readInteger("n", "text", integer, 0, 10, error) && integer == 4,
        "Text was accepted as an integer.");

    double number = 0.25;
    require(file.readNumber("n", "integer", number, 0.0, 10.0, error) && number == 5,
        "A validated number was not read.");
    number = 25;
    require(file.readNumber("n", "large", number, 0.0, 10.0, error) && number == 10,
        "A large number was not clamped.");
    number = 0.5;
    require(file.readNumber("n", "missing", number, 0.0, 1.0, error) && number == 0.5,
        "A missing number changed the default.");
    number = 0.5;
    require(!file.readNumber("n", "text", number, 0.0, 1.0, error) && number == 0.5,
        "Text was accepted as a number.");

    bool flag = false;
    require(file.readFlag("n", "flag", flag, error) && flag, "A validated flag was not read.");
    flag = true;
    require(file.readFlag("n", "missing", flag, error) && flag,
        "A missing flag changed the default.");
    flag = true;
    require(!file.readFlag("n", "integer", flag, error) && flag,
        "A number was accepted as a flag.");

    std::string text = "old";
    require(file.readText("n", "text", text, error) && text == "value",
        "Validated text was not read.");
    text = "old";
    require(file.readText("n", "empty", text, error) && text.empty(),
        "An empty validated text was rejected.");
    text = "old";
    require(file.readText("n", "missing", text, error) && text == "old",
        "A missing text changed the default.");
    text = "old";
    require(!file.readText("n", "integer", text, error) && text == "old",
        "A number was accepted as text.");
    require(error.message.find("n.integer") != std::string::npos,
        "The validated read error does not name the key.");
}

void checkInvalidDocuments()
{
    expectInvalid("", StorageErrorCode::InvalidFormat, "empty document");
    expectInvalid("\n\n", StorageErrorCode::InvalidFormat, "blank document");
    expectInvalid("neuexp-data 2\n", StorageErrorCode::UnsupportedVersion, "future version");
    expectInvalid("neuexp-data\n", StorageErrorCode::InvalidFormat, "missing version");
    expectInvalid("neuexp-data x\n", StorageErrorCode::InvalidFormat, "non-numeric version");
    expectInvalid("neuexp-data 1 extra\n", StorageErrorCode::InvalidFormat, "extra header text");
    expectInvalid("[a]\n", StorageErrorCode::InvalidFormat, "missing header");
    expectInvalid("neuexp-data 1\nkey = 1\n", StorageErrorCode::InvalidFormat,
        "value before section");
    expectInvalid("neuexp-data 1\n[a]\n[a]\n", StorageErrorCode::InvalidFormat,
        "duplicate section");
    expectInvalid("neuexp-data 1\n[a]\nx = 1\nx = 2\n", StorageErrorCode::InvalidFormat,
        "duplicate key");
    expectInvalid("neuexp-data 1\n[]\n", StorageErrorCode::InvalidFormat, "empty section");
    expectInvalid("neuexp-data 1\n[a b]\n", StorageErrorCode::InvalidFormat, "section with space");
    expectInvalid("neuexp-data 1\n[a] junk\n", StorageErrorCode::InvalidFormat,
        "section with trailing text");
    expectInvalid("neuexp-data 1\n[a]\na b = 1\n", StorageErrorCode::InvalidFormat,
        "key with space");
    expectInvalid("neuexp-data 1\n[a]\nplain\n", StorageErrorCode::InvalidFormat,
        "missing equals sign");
    expectInvalid("neuexp-data 1\n[a]\ntext = hello\n", StorageErrorCode::InvalidFormat,
        "unquoted text");
    expectInvalid("neuexp-data 1\n[a]\ntext = \"unterminated\n", StorageErrorCode::InvalidFormat,
        "unterminated string");
    expectInvalid("neuexp-data 1\n[a]\ntext = \"bad\\q\"\n", StorageErrorCode::InvalidFormat,
        "unknown escape");
    expectInvalid("neuexp-data 1\n[a]\ntext = \"bad\\x4\"\n", StorageErrorCode::InvalidFormat,
        "short hex escape");
    expectInvalid("neuexp-data 1\n[a]\ntext = \"tab\there\"\n", StorageErrorCode::InvalidFormat,
        "raw control byte");
    expectInvalid("neuexp-data 1\n[a]\ntext = \"x\" junk\n", StorageErrorCode::InvalidFormat,
        "text after string");
    expectInvalid("neuexp-data 1\n[a]\nnumber = 1,5\n", StorageErrorCode::InvalidFormat,
        "comma in number");
    expectInvalid("neuexp-data 1\n[a]\nnumber = nan\n", StorageErrorCode::InvalidFormat,
        "NaN text");
    expectInvalid("neuexp-data 1\n[a]\nnumber = inf\n", StorageErrorCode::InvalidFormat,
        "infinity text");
    expectInvalid("neuexp-data 1\n[a]\nnumber = 1e\n", StorageErrorCode::InvalidFormat,
        "incomplete exponent");
    expectInvalid("neuexp-data 1\n[a]\nnumber = --1\n", StorageErrorCode::InvalidFormat,
        "double sign");
    expectInvalid("neuexp-data 1\n[a]\nnumber = 1 2\n", StorageErrorCode::InvalidFormat,
        "space in number");
}

void checkSetters()
{
    DataFile file;
    require(!file.setNumber("", "key", 1), "An empty section was accepted.");
    require(!file.setNumber("section", "", 1), "An empty key was accepted.");
    require(!file.setText("a b", "key", "value"), "A section with a space was accepted.");
    require(!file.setFlag("section", "a.b", true), "A key with a dot was accepted.");
    require(!file.setText(std::string_view("a\0b", 3), "key", "value"),
        "A section with an embedded null was accepted.");
    require(!file.setNumber("section", "key", std::numeric_limits<double>::infinity()),
        "A non-finite number was accepted.");
    require(file.serialize() == "neuexp-data 1\n", "A rejected setter changed the document.");

    require(file.setText("section", "value", "text"), "setText failed.");
    double number = 0;
    std::string text = "old";
    bool flag = false;
    require(file.readText("section", "value", text) == ValueStatus::Ok && text == "text",
        "Text was not written.");
    text = "old";
    require(file.readNumber("section", "value", number) == ValueStatus::WrongType
        && number == 0 && text == "old", "Text was accepted as a number.");
    require(file.readFlag("section", "value", flag) == ValueStatus::WrongType && !flag,
        "Text was accepted as a flag.");

    require(file.setNumber("section", "value", 5), "setNumber failed.");
    number = 0;
    require(file.readNumber("section", "value", number) == ValueStatus::Ok && number == 5,
        "A value was not overwritten.");
    text = "old";
    require(file.readText("section", "value", text) == ValueStatus::WrongType && text == "old",
        "An overwritten text was still readable as text.");

    require(file.setText("section", "empty", ""), "setText failed.");
    text = "old";
    require(file.readText("section", "empty", text) == ValueStatus::Ok && text.empty(),
        "An empty string was not written.");
}

void checkFiles()
{
    TestSupport::TempDirectory temporary("neuexp_data_file_test_");
    StorageError error;

    DataFile document;
    require(document.setNumber("a", "b", 1), "setNumber failed.");

    const std::filesystem::path missing = temporary.path() / "missing.neuexp";
    require(document.load(missing, error), error.message);
    require(document.serialize() == "neuexp-data 1\n",
        "A missing file did not produce an empty document.");

    require(!document.load("relative.neuexp", error) && error.code == StorageErrorCode::InvalidPath,
        "A relative load path was accepted.");
    require(!document.save("relative.neuexp", error) && error.code == StorageErrorCode::InvalidPath,
        "A relative save path was accepted.");

    require(document.setNumber("a", "b", 1), "setNumber failed.");
    const std::filesystem::path target = temporary.path() / "nested" / "deeper" / "profile.neuexp";
    require(document.save(target, error), error.message);
    require(std::filesystem::is_regular_file(target), "The data file was not created.");
    std::filesystem::path temporaryPath = target;
    temporaryPath += ".tmp";
    require(!std::filesystem::exists(temporaryPath), "A temporary file was left behind.");

    DataFile loaded;
    require(loaded.load(target, error), error.message);
    double number = 0;
    require(loaded.readNumber("a", "b", number) == ValueStatus::Ok && number == 1,
        "A saved number was not loaded.");

    DataFile replacement;
    require(replacement.setText("a", "b", "long replacement value"), "setText failed.");
    require(replacement.save(target, error), error.message);
    require(loaded.load(target, error), error.message);
    std::string text;
    require(loaded.readText("a", "b", text) == ValueStatus::Ok
        && text == "long replacement value", "The target file was not replaced.");
    require(!loaded.has("a", "one"), "A stale key survived replacement.");

    const std::filesystem::path headerOnly = temporary.path() / "header_only.neuexp";
    DataFile empty;
    require(empty.save(headerOnly, error), error.message);
    require(readBinary(headerOnly) == "neuexp-data 1\n", "An empty document was not saved.");
    DataFile loadedEmpty;
    require(loadedEmpty.load(headerOnly, error), error.message);
    require(loadedEmpty.serialize() == "neuexp-data 1\n",
        "An empty saved document was not loaded.");

    const std::filesystem::path directoryTarget = temporary.path() / "target_directory";
    std::filesystem::create_directories(directoryTarget);
    require(!document.save(directoryTarget, error) && error.code == StorageErrorCode::Io,
        "Saving onto a directory succeeded.");
    require(std::filesystem::is_directory(directoryTarget), "The directory target was changed.");
    std::filesystem::path directoryTemporary = directoryTarget;
    directoryTemporary += ".tmp";
    require(!std::filesystem::exists(directoryTemporary), "A temporary file was left behind.");
    require(!document.load(directoryTarget, error) && error.code == StorageErrorCode::Io,
        "Loading a directory succeeded.");

    const std::filesystem::path blocker = temporary.path() / "blocker";
    writeBinary(blocker, "not a directory");
    const std::filesystem::path blockedTarget = blocker / "profile.neuexp";
    require(!document.save(blockedTarget, error) && error.code == StorageErrorCode::Io,
        "Saving below a file succeeded.");
    require(std::filesystem::is_regular_file(blocker), "The blocking file was changed.");

    const std::filesystem::path corrupt = temporary.path() / "corrupt.neuexp";
    writeBinary(corrupt, "not a data file");
    DataFile current;
    require(current.setNumber("keep", "value", 7), "setNumber failed.");
    const std::string currentText = current.serialize();
    require(!current.load(corrupt, error) && error.code == StorageErrorCode::InvalidFormat,
        "A corrupt file was accepted.");
    require(current.serialize() == currentText, "A failed load changed the document.");

    const std::filesystem::path legacy = temporary.path() / "legacy.neuexp";
    writeBinary(legacy, std::string("\xEF\xBB\xBF") +
        "neuexp-data 1\r\n[s]\r\nvalue = 7\r\n");
    DataFile legacyFile;
    require(legacyFile.load(legacy, error), error.message);
    number = 0;
    require(legacyFile.readNumber("s", "value", number) == ValueStatus::Ok && number == 7,
        "A CRLF file with a BOM was not read.");

    const std::filesystem::path noNewline = temporary.path() / "no_newline.neuexp";
    writeBinary(noNewline, "neuexp-data 1\n[s]\nvalue = 1");
    DataFile noNewlineFile;
    require(noNewlineFile.load(noNewline, error), error.message);
    number = 0;
    require(noNewlineFile.readNumber("s", "value", number) == ValueStatus::Ok && number == 1,
        "A file without a final newline was not read.");

    const std::filesystem::path lfFile = temporary.path() / "lf.neuexp";
    require(document.save(lfFile, error), error.message);
    const std::string bytes = readBinary(lfFile);
    require(bytes.find('\r') == std::string::npos, "A saved file contains CR.");
    require(bytes == document.serialize(), "Saved bytes differ from serialize().");

    const std::filesystem::path emptyFile = temporary.path() / "empty.neuexp";
    writeBinary(emptyFile, "");
    DataFile emptyCandidate;
    require(!emptyCandidate.load(emptyFile, error) && error.code == StorageErrorCode::InvalidFormat,
        "An empty file was accepted.");
}
}

int main()
{
    try {
        checkParsing();
        checkRoundTrip();
        checkUnknownEntriesPreserved();
        checkStringEscaping();
        checkNumbers();
        checkValidatedReads();
        checkInvalidDocuments();
        checkSetters();
        checkFiles();
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
