// Copyright 2026 Timothy Place
// Defect 8: a specialization that is its own general type, through another.
// Expect opensysml: error: Svf participates in a specialization cycle
// Expect pilot: none
// Expect check_model: a cycle of specializations: .*Stage.*Svf|a cycle of specializations: .*Svf.*Stage

package CyclicSpecialization {
    part def Stage :> Svf;
    part def Svf :> Stage;
}
