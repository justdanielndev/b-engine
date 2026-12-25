#include "engine/fonts.h"

#include "third_party/blink/public/common/web_preferences/web_preferences.h"

namespace engine {

void SetFonts(blink::web_pref::WebPreferences* prefs) {
  const char* any = blink::web_pref::kCommonScript;
  prefs->standard_font_family_map[any] = u"Times";
  prefs->serif_font_family_map[any] = u"Times";
  prefs->sans_serif_font_family_map[any] = u"Helvetica";
  prefs->fixed_font_family_map[any] = u"Menlo";
  prefs->cursive_font_family_map[any] = u"Apple Chancery";
  prefs->fantasy_font_family_map[any] = u"Papyrus";
  prefs->math_font_family_map[any] = u"STIX Two Math";
  prefs->standard_font_family_map["Jpan"] = u"Hiragino Kaku Gothic ProN";
  prefs->serif_font_family_map["Jpan"] = u"Hiragino Mincho ProN";
  prefs->sans_serif_font_family_map["Jpan"] = u"Hiragino Kaku Gothic ProN";
  prefs->fixed_font_family_map["Jpan"] = u"Osaka";
  prefs->standard_font_family_map["Hang"] = u"Apple SD Gothic Neo";
  prefs->serif_font_family_map["Hang"] = u"AppleMyungjo";
  prefs->sans_serif_font_family_map["Hang"] = u"Apple SD Gothic Neo";
  prefs->standard_font_family_map["Hans"] = u"PingFang SC";
  prefs->serif_font_family_map["Hans"] = u"Songti SC";
  prefs->sans_serif_font_family_map["Hans"] = u"PingFang SC";
  prefs->cursive_font_family_map["Hans"] = u"Kaiti SC";
  prefs->standard_font_family_map["Hant"] = u"PingFang TC";
  prefs->serif_font_family_map["Hant"] = u"Songti TC";
  prefs->sans_serif_font_family_map["Hant"] = u"PingFang TC";
  prefs->cursive_font_family_map["Hant"] = u"Kaiti TC";
  prefs->standard_font_family_map["Deva"] = u"Devanagari MT";
  prefs->serif_font_family_map["Deva"] = u"Devanagari MT";
  prefs->sans_serif_font_family_map["Deva"] = u"Kohinoor Devanagari";
  prefs->fixed_font_family_map["Deva"] = u"Menlo";
}

}
