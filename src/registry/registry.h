#ifndef REGISTRY_H
#define REGISTRY_H

#include <windows.h>

// Register application as a browser handler
// Returns TRUE on success
BOOL RegisterAsBrowser(const char* exePath);

// Unregister application as a browser handler
// Returns TRUE on success
BOOL UnregisterAsBrowser(void);

// Check if application is registered as browser
BOOL IsRegisteredAsBrowser(void);

// Check if application is the default browser for http/https
BOOL IsDefaultBrowser(void);

// Ask the user to make this application the default browser (requires prior
// registration). Windows only lets the user do this, so it opens the
// default-apps settings page; call IsDefaultBrowser() afterwards to find out
// what they chose.
void SetAsDefaultBrowser(void);

#endif // REGISTRY_H
