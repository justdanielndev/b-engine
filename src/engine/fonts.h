#ifndef ENGINE_FONTS_H_
#define ENGINE_FONTS_H_

namespace blink::web_pref {
struct WebPreferences;
}

namespace engine {

void SetFonts(blink::web_pref::WebPreferences* prefs);

}

#endif
