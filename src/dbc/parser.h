#pragma once

#include <string_view>

#include "dbc/ast.h"
#include "diagnostics.h"

namespace dbc {

// Builds the AST from DBC source. Lines that are unsupported or structurally broken are skipped
// and reported through `diags`; parsing never aborts on them.
Database parse_database(std::string_view src, DiagnosticSink& diags);

}  // namespace dbc
