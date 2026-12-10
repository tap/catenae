// Copyright 2026 Timothy Place
// Defect 6: a satisfy of a requirement that does not exist.
// Expect opensysml: error: unresolved reference: CAT-LIB-999\b

package SatisfyOfMissingRequirement {
    requirement <'CAT-LIB-001'> 'Frame for frame';
    part def Svf;
    part def Family {
        part svf : Svf;
        satisfy 'CAT-LIB-999' by svf;
    }
}
