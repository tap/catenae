// Copyright 2026 Timothy Place
// Defect 9: a syntax error.
// Expect opensysml: error: expected a name
// Expect pilot: error: no viable alternative at input ';'

package SyntaxError {
    part def Svf {
        attribute channels : ;
    }
}
