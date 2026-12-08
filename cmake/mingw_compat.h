// Only force-included for MinGW builds: older MinGW-w64 headers lack a few UI Automation / Windows Media definitions used by JUCE.
#pragma once
#if defined (__MINGW32__)
enum CaretPosition { CaretPosition_Unknown = 0, CaretPosition_EndOfLine = 1, CaretPosition_BeginningOfLine = 2 };
#ifndef NS_E_NO_MORE_SAMPLES
 #define NS_E_NO_MORE_SAMPLES ((HRESULT) 0xC00D0BCFL)
#endif
#endif
