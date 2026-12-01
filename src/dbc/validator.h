#pragma once

#include "dbc/ast.h"
#include "diagnostics.h"

// Applies the twelve conformance rules DBC0001..DBC0012 to a parsed database in message
// declaration order: one diagnostic per offending signal or message, carrying the line of the
// offending statement. Parse notices (DBC0100/DBC0101) come from the parser, not from here.
void validate(const dbc::Database& db, DiagnosticSink& sink);
