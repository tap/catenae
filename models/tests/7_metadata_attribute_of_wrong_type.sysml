// Copyright 2026 Timothy Place
// Defect 7: a metadata attribute given a value of the wrong type.
// Expect opensysml: error: cannot bind Natural value to a feature typed by String
// Expect pilot: warning: Bound features should have conforming types

package MetadataAttributeOfWrongType {
    private import ScalarValues::*;
    metadata def Specified {
        attribute documents : String[1..*];
    }
    part def Svf {
        @Specified { documents = 42; }
    }
}
