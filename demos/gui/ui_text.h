#pragma once

#include <cstddef>
#include <string_view>

namespace GuiDemo
{
// Ключи таблицы переводов, которые использует демо. Порядок совпадает с UiTextKeys.
enum class UiText
{
    MenuTitle,
    MenuStart,
    MenuSettings,
    MenuExit,

    PauseTitle,
    PauseResume,
    PauseSettings,
    PauseMainMenu,

    SettingsTitle,
    SettingsLanguage,
    SettingsScale,
    SettingsSpinSpeed,
    SettingsControls,
    SettingsResetFlight,
    SettingsOrbit,
    SettingsVSync,
    SettingsImages,
    SettingsBitmap,
    SettingsFiltering,
    SettingsApply,
    SettingsCancel,
    SettingsSaved,
    SettingsLanguageSaved,
    SettingsCaptureKey,
    SettingsCaptureCancelled,
    SettingsKeyConflict,
    SettingsKeyAssigned,

    LanguageRu,
    LanguageEn,

    GameFlightTime,
    GameRecord,
    GamePause,
    GameReset,
    GameOrbit,

    StatusHint,

    Count
};

// Все ключи демо в одном массиве; порядок совпадает с UiText.
inline constexpr std::string_view UiTextKeys[] =
{
    "menu.title",
    "menu.start",
    "menu.settings",
    "menu.exit",

    "pause.title",
    "pause.resume",
    "pause.settings",
    "pause.mainMenu",

    "settings.title",
    "settings.language",
    "settings.scale",
    "settings.spinSpeed",
    "settings.controls",
    "settings.resetFlight",
    "settings.orbit",
    "settings.vsync",
    "settings.images",
    "settings.bitmap",
    "settings.filtering",
    "settings.apply",
    "settings.cancel",
    "settings.saved",
    "settings.languageSaved",
    "settings.captureKey",
    "settings.captureCancelled",
    "settings.keyConflict",
    "settings.keyAssigned",

    "language.ru",
    "language.en",

    "game.flightTime",
    "game.record",
    "game.pause",
    "game.reset",
    "game.orbit",

    "status.hint"
};

static_assert(sizeof(UiTextKeys) / sizeof(UiTextKeys[0])
    == static_cast<std::size_t>(UiText::Count), "Every UiText must have a key.");

// Ключ таблицы переводов; id должен быть меньше UiText::Count.
inline constexpr std::string_view textKey(UiText id)
{
    return UiTextKeys[static_cast<std::size_t>(id)];
}
}
