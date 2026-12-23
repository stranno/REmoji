#pragma once

#include <cstdint>

namespace ui_text {
enum class Preference : std::uint32_t { System = 0, English = 1, Spanish = 2 };
enum class Language { English, Spanish };

constexpr Language resolve(std::uint32_t preference, bool system_spanish) {
    if (preference == static_cast<std::uint32_t>(Preference::English)) return Language::English;
    if (preference == static_cast<std::uint32_t>(Preference::Spanish)) return Language::Spanish;
    return system_spanish ? Language::Spanish : Language::English;
}
constexpr const wchar_t* language_name(Language language) {
    return language == Language::Spanish ? L"Spanish" : L"English";
}
constexpr const wchar_t* preference_name(std::uint32_t preference) {
    return preference == static_cast<std::uint32_t>(Preference::Spanish) ? L"Spanish" :
        preference == static_cast<std::uint32_t>(Preference::English) ? L"English" : L"System";
}
struct Text { const wchar_t* en; const wchar_t* es; };
constexpr const wchar_t* translate(Language language, Text text) {
    return language == Language::Spanish ? text.es : text.en;
}

// Static, embedded strings. No external resources, maps or runtime allocations.
inline constexpr Text menu_title{L"[ MENU ]", L"[ MENÚ ]"};
inline constexpr Text capture_hotkey{L"Press a shortcut with modifiers (ESC cancels)", L"Pulsa un atajo con modificadores (ESC cancela)"};
inline constexpr Text used{L"USED", L"USADOS"};
inline constexpr Text emoji{L"EMOJI", L"EMOJI"};
inline constexpr Text kaomoji{L"KAOMOJI", L"KAOMOJI"};
inline constexpr Text symbols{L"SYMBOLS", L"SÍMBOLOS"};
inline constexpr Text extra{L"EXTRA", L"EXTRA"};
inline constexpr Text no_results{L"No results.", L"No hay resultados."};
inline constexpr Text cancelled{L"Cancelled: release the keys", L"Cancelado: suelta las teclas"};
inline constexpr Text scrolling{L"Move up/down; release SPACE to pick", L"Mueve arriba/abajo; suelta ESPACIO para elegir"};
inline constexpr Text releasing{L"RELEASE the remaining keys", L"SUELTA las teclas restantes"};
inline constexpr Text dwell{L"Hold the pointer over the tab (1 s)", L"Mantén el puntero sobre la pestaña (1 s)"};
inline constexpr Text choose{L"Move the pointer and RELEASE the shortcut", L"Mueve el puntero y SUELTA el atajo para elegir"};
inline constexpr Text wheel{L"WHEEL scroll  ESC cancel", L"RUEDA desplazar  ESC cancelar"};
inline constexpr Text space_wheel{L"SPACE + mouse / WHEEL scroll  ESC cancel", L"ESPACIO + ratón / RUEDA desplazar  ESC cancelar"};
inline constexpr Text normal_keys{L"ENTER paste  CTRL+ENTER copy  TAB section  F2 pin", L"ENTER pegar  CTRL+ENTER copiar  TAB sección  F2 fijar"};
inline constexpr Text menu_keys{L"ESC hide  F10 menu", L"ESC ocultar  F10 menú"};
inline constexpr Text hide{L"Hide", L"Ocultar"};
inline constexpr Text open{L"Open REmoji", L"Abrir REmoji"};
inline constexpr Text stats{L"Copy performance statistics", L"Copiar estadísticas de rendimiento"};
inline constexpr Text unpin{L"Unpin selection", L"Desfijar selección"};
inline constexpr Text pin{L"Pin selection", L"Fijar selección"};
inline constexpr Text change_hotkey{L"Change shortcut (", L"Cambiar atajo ("};
inline constexpr Text unavailable{L" (unavailable)", L" (no disponible)"};
inline constexpr Text emoji_reserved{L"Emoji key: reserved or in use by Windows", L"Tecla Emoji: reservada o en uso por Windows"};
inline constexpr Text win_dot_reserved{L"Win + . : reserved or in use by Windows", L"Win + . : reservado o en uso por Windows"};
inline constexpr Text auto_paste{L"Automatically paste on selection", L"Pegar automáticamente al seleccionar"};
inline constexpr Text quick_select{L"Quick selection (hold shortcut)", L"Selección rápida (mantener atajo)"};
inline constexpr Text autostart{L"Start with Windows", L"Iniciar con Windows"};
inline constexpr Text tray{L"Show notification-area icon", L"Mostrar icono de bandeja"};
inline constexpr Text settings_folder{L"Open settings folder", L"Abrir carpeta de configuración"};
inline constexpr Text atlas{L"Fluent Flat (embedded atlas)", L"Fluent Flat (atlas integrado)"};
inline constexpr Text monochrome{L"Monochrome (comparison)", L"Monocromo (comparación)"};
inline constexpr Text direct_color{L"Direct color (compatibility)", L"Color directo (compatibilidad)"};
inline constexpr Text renderer{L"Emoji renderer", L"Renderizado de emojis"};
inline constexpr Text language{L"Language / Idioma", L"Idioma / Language"};
inline constexpr Text system_language{L"System default", L"Idioma del sistema"};
inline constexpr Text english{L"English", L"English"};
inline constexpr Text spanish{L"Español", L"Español"};
inline constexpr Text exit{L"Exit REmoji", L"Salir de REmoji"};
inline constexpr Text tray_warning{L"Configure an available shortcut first so you can reopen REmoji.", L"Configura primero un atajo disponible para poder volver a abrir REmoji."};
inline constexpr Text autostart_error{L"Could not change startup with Windows.", L"No se pudo modificar el inicio con Windows."};
inline constexpr Text hotkey_error{L"Shortcut reserved or in use. Try another one.", L"Atajo reservado o en uso. Prueba otro."};
inline constexpr Text search{L"Search...", L"Buscar..."};
inline constexpr Text no_hotkeys{L"No shortcuts or notification-area icon are available.", L"No hay atajos ni bandeja disponibles."};
inline constexpr Text d2d_init_error{L"Direct2D / DirectWrite initialization failed.", L"Error al iniciar Direct2D / DirectWrite."};
inline constexpr Text software_target_error{L"Direct2D software target unavailable. Exit REmoji and restart with --automatic-target.", L"Renderizado por software no disponible. Cierra REmoji y reinicia con --automatic-target."};
inline constexpr Text d2d_target_error{L"Direct2D is unavailable. Reopen REmoji or update the display driver.", L"Direct2D no está disponible. Vuelve a abrir REmoji o actualiza el controlador gráfico."};
}
