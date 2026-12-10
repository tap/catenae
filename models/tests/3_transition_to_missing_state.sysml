// Copyright 2026 Timothy Place
// Defect 3: a transition to a state that does not exist.
// Expect opensysml: error: unresolved reference: redy\b

package TransitionToMissingState {
    item def Reset;
    state def Lifecycle {
        entry; then notReset;
        state notReset;
        state ready;
        transition first notReset accept Reset then redy;
    }
}
