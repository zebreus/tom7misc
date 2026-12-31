
#ifndef _CC_LIB_GEOM_JOHNSON_SOLIDS_H
#define _CC_LIB_GEOM_JOHNSON_SOLIDS_H

#include <string_view>

#include "polyhedra.h"

// For n in 1..92.
// Note that these are only accurate to about ten digits.
Polyhedron JohnsonSolid(int n);

std::string_view JohnsonSolidName(int n);

#endif

