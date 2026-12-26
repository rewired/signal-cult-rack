#pragma once
#include <rack.hpp>

inline rack::Plugin* pluginInstance = nullptr;
void registerDrift(rack::Plugin*);
void registerFilterRite(rack::Plugin*);
