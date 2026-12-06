// Armored Core For Answer - starting the game again with the same arguments.
#pragma once

// Starts a helper that waits a few seconds, for this copy to finish closing,
// and then runs the game again with the same command line and working folder.
// Returns false if the helper could not be started. The caller closes the game.
bool AcfaRelaunchSelf();
