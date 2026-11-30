#ifndef GEYSEROS_STARTUP_H
#define GEYSEROS_STARTUP_H

#include <stdbool.h>

/* Runs the graphical GeyserOS Startup splash sequence.
 * Returns true if the user pressed F8 / E to enter Emergency Mode. */
bool startup_run(bool force_emergency);

#endif /* GEYSEROS_STARTUP_H */
