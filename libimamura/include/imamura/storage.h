// Where the system keeps an application's data.
#ifndef IMAMURA_STORAGE_H
#define IMAMURA_STORAGE_H

namespace Imamura {

// Writes the folder for the application's data as UTF-8, ending in a separator, and creates it when it is missing. False
// when the system gives none or it does not fit.
bool GetDataFolder(const char* application, char* folder, int size);

} // namespace Imamura

#endif
