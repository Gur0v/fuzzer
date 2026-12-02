#pragma once

#include <cairo.h>
#include <string>

// Returns a surface owned by the caller, or nullptr if the icon cannot be loaded.
cairo_surface_t* load_icon(const std::string& name, const std::string& theme, int size);
