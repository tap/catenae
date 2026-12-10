// Copyright 2026 Timothy Place
// Defect 1: an undefined type.
// Expect opensysml: error: unresolved reference: Stagee\b
// Expect pilot: error: Couldn't resolve reference to Classifier 'Stagee'

package UndefinedType {
    part def Stage;
    part def Svf :> Stagee;
}
