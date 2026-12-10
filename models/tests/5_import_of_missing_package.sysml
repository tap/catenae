// Copyright 2026 Timothy Place
// Defect 5: an import of a package that does not exist.
// Expect opensysml: error: unresolved reference: CatenaeContractz\b
// Expect pilot: error: Couldn't resolve reference to Namespace 'CatenaeContractz'

package ImportOfMissingPackage {
    private import CatenaeContractz::*;
    part def Svf;
}
