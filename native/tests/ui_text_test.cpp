#include "../ui_text.h"
#include <cassert>
#include <string_view>

using namespace ui_text;
using namespace std::literals;

int main() {
    assert(resolve(0, false) == Language::English);
    assert(resolve(0, true) == Language::Spanish);
    assert(resolve(1, true) == Language::English);
    assert(resolve(2, false) == Language::Spanish);
    assert(resolve(99, false) == Language::English);
    assert(translate(Language::English, search) == L"Search..."sv);
    assert(translate(Language::Spanish, search) == L"Buscar..."sv);
    assert(translate(Language::English, symbols) == L"SYMBOLS"sv);
    assert(translate(Language::Spanish, symbols) == L"SÍMBOLOS"sv);
    assert(translate(Language::English, quick_select) == L"Quick selection (hold shortcut)"sv);
    assert(translate(Language::Spanish, quick_select) == L"Selección rápida (mantener atajo)"sv);
    constexpr Text entries[] = {
        menu_title,
        capture_hotkey,
        used,
        emoji,
        kaomoji,
        symbols,
        extra,
        no_results,
        cancelled,
        scrolling,
        releasing,
        dwell,
        choose,
        wheel,
        space_wheel,
        normal_keys,
        menu_keys,
        hide,
        open,
        stats,
        unpin,
        pin,
        change_hotkey,
        unavailable,
        emoji_reserved,
        win_dot_reserved,
        auto_paste,
        quick_select,
        autostart,
        tray,
        settings_folder,
        atlas,
        monochrome,
        direct_color,
        renderer,
        language,
        system_language,
        english,
        spanish,
        exit,
        tray_warning,
        autostart_error,
        hotkey_error,
        search,
        no_hotkeys,
        d2d_init_error,
        software_target_error,
        d2d_target_error,
    };
    for(auto entry:entries){
        assert(entry.en && *entry.en && entry.es && *entry.es);
    }
}
