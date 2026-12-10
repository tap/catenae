// Copyright 2026 Timothy Place
// Defect 4: two members of one namespace with one name.
// Expect opensysml: error: Duplicate of other owned member name
// Expect pilot: warning: Duplicate of other owned member name

package DuplicateName {
    part def Svf;
    part def Svf;
}
