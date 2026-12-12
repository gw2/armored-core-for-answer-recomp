// Armored Core: For Answer - the logos and the opening movie before the title screen. See acfa_intro.cpp.

#pragma once

// A click (from the window's thread) while a logo is up: skips it and the ones after it. False if there is nothing to skip.
bool AcfaSkipLogos();
bool AcfaLogosShowing();
