// Copyright 2026 Timothy Place
// Defect 2: a redefinition of a feature the general type does not have.
// Expect opensysml: error: unresolved reference: chanels\b
// Expect pilot: error: Couldn't resolve reference to Feature 'chanels'

package RedefinedMissingFeature {
    private import ScalarValues::*;
    part def Stage {
        attribute channels : Natural;
    }
    part def Svf :> Stage {
        attribute :>> chanels = 2;
    }
}
