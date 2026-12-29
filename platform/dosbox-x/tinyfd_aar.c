/*
 * tinyfiledialogs for AAR images. DOSBox-X's menus call these for file
 * pickers and message boxes; on the Amiga there is no host dialog program
 * to run, so every dialog is reported as cancelled, as tinyfiledialogs
 * itself does when it finds none. DOSBox-X then falls back to its own
 * in-emulator prompts or the command line.
 */
#include "tinyfiledialogs.h"

#include <stddef.h>

int tinyfd_messageBox(char const *aTitle, char const *aMessage, char const *aDialogType,
                      char const *aIconType, int aDefaultButton)
{
    (void)aTitle; (void)aMessage; (void)aDialogType; (void)aIconType;
    return aDefaultButton;
}

char *tinyfd_inputBox(char const *aTitle, char const *aMessage, char const *aDefaultInput)
{
    (void)aTitle; (void)aMessage; (void)aDefaultInput;
    return NULL;
}

char *tinyfd_saveFileDialog(char const *aTitle, char const *aDefaultPathAndOrFile,
                            int aNumOfFilterPatterns, char const * const *aFilterPatterns,
                            char const *aSingleFilterDescription)
{
    (void)aTitle; (void)aDefaultPathAndOrFile; (void)aNumOfFilterPatterns;
    (void)aFilterPatterns; (void)aSingleFilterDescription;
    return NULL;
}

char *tinyfd_openFileDialog(char const *aTitle, char const *aDefaultPathAndOrFile,
                            int aNumOfFilterPatterns, char const * const *aFilterPatterns,
                            char const *aSingleFilterDescription, int aAllowMultipleSelects)
{
    (void)aTitle; (void)aDefaultPathAndOrFile; (void)aNumOfFilterPatterns;
    (void)aFilterPatterns; (void)aSingleFilterDescription; (void)aAllowMultipleSelects;
    return NULL;
}

char *tinyfd_selectFolderDialog(char const *aTitle, char const *aDefaultPath)
{
    (void)aTitle; (void)aDefaultPath;
    return NULL;
}
