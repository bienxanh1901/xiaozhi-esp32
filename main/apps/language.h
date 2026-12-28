#pragma once

#include "assets/lang_config.h"

// The apps are written in Vietnamese and English. They show the firmware's
// language: English when that is English, else Vietnamese. It is set before
// the screens are built and does not change until a restart.
namespace apps {

inline bool InEnglish() { return Lang::CODE[0] == 'e' && Lang::CODE[1] == 'n'; }

// The text in the language shown. Checked as a printf format when used as one.
__attribute__((format_arg(1), format_arg(2))) inline const char* Tr(const char* vietnamese,
                                                                    const char* english) {
    return InEnglish() ? english : vietnamese;
}

}  // namespace apps
