#pragma once

#include <string>
#include <vector>

#include "dbc/ast.h"
#include "diagnostics.h"

// Renders the whole lint result as one JSON object: message and signal counts plus every
// diagnostic. Severity is derived from the code so callers do not have to carry it.
std::string to_json(const std::vector<Diagnostic>& diags, const dbc::Database& db);
