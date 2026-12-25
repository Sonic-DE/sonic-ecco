// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 SonicDE contributors

#include <Sonic/Logging/Log>

// The file manager's own component, for the program and the sources it shares
// with its tests; a test that declares its own never links this one in.
SONIC_LOGGING_COMPONENT("org.sonicde.ecco")
