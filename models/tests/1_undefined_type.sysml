// Copyright 2026 Timothy Place
// Defect 1: an undefined type.
// Expect opensysml: error: unresolved reference: Stagee\b

package UndefinedType {
    part def Stage;
    part def Svf :> Stagee;
}
