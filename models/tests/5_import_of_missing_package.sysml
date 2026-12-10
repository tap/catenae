// Copyright 2026 Timothy Place
// Defect 5: an import of a package that does not exist.
// Expect opensysml: error: unresolved reference: CatenaeContractz\b

package ImportOfMissingPackage {
    private import CatenaeContractz::*;
    part def Svf;
}
