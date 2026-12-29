/*
 * Windows host runner builds only: GUID and property-key definitions that
 * DOSBox-X's bundled FluidSynth (WASAPI driver) refers to but MinGW's import
 * libraries do not provide. Defining INITGUID first makes the header emit them.
 */
#ifdef _WIN32
#include <windows.h>
#include <initguid.h>
#include <wtypes.h>
#include <functiondiscoverykeys_devpkey.h>
#endif
