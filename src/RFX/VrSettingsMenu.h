#pragma once
#include "XrSessionClient.h"
namespace CleanVR { namespace SettingsMenu {
bool Open(const Runtime::Frame&);
bool Active();
void AtmosphereSelection(int& timeOfDay, int& weatherVisibility);
void Close();
void Input(const Runtime::Frame&);
void Present();
}}
