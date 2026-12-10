#pragma once
#include "markaz_telemetry.h"

// The protected package has no confirmed live frequency or sensor units.
// Generate this RAQIB-only file from an operator-supplied active receiver
// profile with phase5/configure_profile.py. Until then, MARKAZ TX is locked.
namespace markaz_configuration {
inline markaz_link::Profile profile() { return markaz_link::Profile{}; }
} // namespace markaz_configuration
