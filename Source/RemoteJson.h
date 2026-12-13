#pragma once

#include "LrcParser.h"

#include <string>

namespace karaoke
{

/** Escapes a UTF-8 string for use inside a JSON string literal (quotes not included). */
std::string jsonEscape (const std::string& s);

/** Full lyrics payload for the browser view. "offset" = file offset + user offset (positive = earlier). */
std::string makeLyricsJson (const Lyrics& lyrics, double userOffset, int version);

/** Small, frequently polled playhead payload. */
std::string makeStateJson (double timeSeconds, bool playing, int version);

} // namespace karaoke
