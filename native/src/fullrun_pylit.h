#pragma once

// Top-level literal constants of a Python module (ast.literal_eval of each
// `NAME = <literal>`; tuples and sets as lists, dict(k=v) calls as dicts),
// for the full-run port's tuning tables kept in .py files.

#include "fullrun_py.h"

namespace fullrun {

Dictionary py_literals(const std::string &source);

} // namespace fullrun
