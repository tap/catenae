# Findings of the exploration (R1 to R8)

What `README.md` section 1 asks, measured on 2026-12-06 against the library at `3db42b2`.
Everything here is throwaway evidence: no library file changed. Each finding names the program
that prints its numbers; the commands are in `README.md` section 4. A full scale (FS) is the
output's; a joint holds 4 of them in q15 and 8 in q31 and Q4.27 (Q4.27 runs q31's integers and
is not run separately). "Asks" is what the model in double, with no word, puts in a joint;
"wraps" is the ladder's own joint leaving its word; "stays wrong" is a run still more than 1/100
FS from the new design run alone over the same input, 18,000 to 20,000 frames after the change,
long after any linear transient of these filters has died.

## R1. `biquad`'s own redesign can wrap a joint, and the filter stays wrong

Under full-scale noise and sines, a jump between two of the eight unlike sections wraps the last
joint in 24 of the 56 pairs in q15 and 16 in q31, and 22 and 11 of those pairs stay wrong. The
model asks the last joint for up to 92.8 FS. Between Butterworths of order 8 at 0.01 and 0.4 it
wraps one direction of the two in either format and stays wrong; it asks for 13.3 FS inner and
25.9 FS last. (`recovery`, `asks`)

The history of direct form I is the signal's: the last joint's history is the old filter's
output, and a new section whose poles lie low integrates the difference of two such frames,
which after a filter of high frequencies is large. A two's-complement section that overflows can
then hold an oscillation of its own (Ebert, Mazo and Taylor, "Overflow Oscillations in Digital
Filters", Bell Syst. Tech. J. 48 (9), 2999-3020, 1969). Here it holds one under the input as
well. No requirement of `biquad`'s states this: CAT-BIQUAD-002 says the redesign is a step, and
the limits that state a wrap (CAT-BIQUAD-010, 013 and 017) are of one design.

## R2. A redesign that changes the gain shift scales the output's history

Of 186 adjustments of +1 dB on a peaking section or a shelf, 4 change the gain shift. The jump
wraps in 2 of those 4 in either format (q15's stay wrong, q31's come back) and in none of the
182 that keep it. With the last joint's two histories shifted to the new gain shift when the
design changes, none of the 4 wraps. (`recovery`, `jump_rescaled`)

`biquad` cannot make that shift itself. `set_design` belongs to the configuration and does not
see the state (D34). The stage would have to keep the gain shift it last ran at in its state, as
`ramped_biquad` keeps its goal.

## R3. For adjustments, the ramp stays inside the word

Over the 558 runs of +1 dB adjustments (each pair at 48, 480 and 4,800 frames), including the 12
that change the gain shift, the ramp asks the last joint for at most 3.54 FS. Each filter from
rest asks the same 3.54 FS under the same noise, and nothing wraps in either format. Over the
168 runs that move a cutoff by a semitone or an octave (low-pass, high-pass, Butterworths of
order 4 and 8), it asks for 1.42 FS inner and 2.88 FS last, and the jump asks for 1.67 and 3.69.
Nothing wraps. (`asks`, `recovery`)

## R4. Between unlike filters, the ramp can wrap, and stay wrong

Between the eight unlike sections the ramp asks for up to 48.1 FS. It wraps in 48 of 168 runs in
q15 and 20 in q31, and 13 and 8 of those runs stay wrong. That is fewer than the jump, which
wraps in 24 and 16 of the 56 pairs whatever the length and stays wrong in 22 and 11 (R1).
Through the Butterworths' ramp it asks for 53.6 FS inner and 206.7 FS last. All 6 runs wrap in
either format, and 4 and 3 of them stay wrong, more than the jump. This is the float card's
limit carried (CAT-RAMPED-BIQUAD-013): the rows between unlike filters are no design, and the
ramp is for a change a listener would call an adjustment. In fixed point, louder than either
filter means a wrap, and a wrap may last until the stage is reset.
(`asks`, `recovery`)

## R5. Saturating while the rows move does not bound it

With each joint saturated to its word while the rows move, and wrapping again once they rest, 43
of the 168 runs between unlike sections saturate in q15. 18 of them then wrap under the new
design's own arithmetic, and 10 stay wrong (against 48 and 13 when the ramp wraps throughout).
In q31, 14 runs saturate, 12 wrap and 6 stay wrong. Through the Butterworths' ramp, 4 of 6 runs
wrap in q15 and 3 in q31, and 2 stay wrong in each. Saturation moves the wrap past the ramp's
end and buys no bound. (`saturating`)

## R6. A crossfade from rest never wraps, at twice the cost and with an onset

A crossfade of two cascades, the new one started from rest, wraps in no run of any set. It asks
the joints for what each filter asks from rest: 3.54 FS between single sections, and 1.40 FS
inner and 1.70 FS last for the Butterworths. It is bounded wherever each design switched on from
rest is, which CAT-BIQUAD-017 does not promise at the +12 dB edge. Its costs:

- a second cascade's state, held always, and twice the sections while it fades;
- an onset: the new filter starts from rest, so under a fade shorter than that filter's own
  settling its start shows. A constant of 0.5, settled in a low-pass at 0.01 that becomes one
  at 0.1, leaves its level by 0.0150, 0.00150 and 0.000150 over fades of 48, 480 and 4,800
  frames, with largest steps of 0.0097, 0.00098 and 0.000097, where the jump and the ramp do
  not move it at all (R7);
- what is left afterwards: 2,000 frames after a +1 dB adjustment ends, the output is up to 0.041
  FS from the new filter run alone, where the jump leaves 0.0041 and the ramp 0.0038 (1,336, 133
  and 126 LSBs in q15). The old filter's history is nearer the new filter's settled state than
  rest is;
- while it fades, the output is the sum of two filters' outputs, not the output of a filter.

(`asks`, `recovery`)

## R7. Direct form I leaves a constant alone

The float card's swell (CAT-RAMPED-BIQUAD-011) comes from the transposed form. Under the same
change (a constant settled in a low-pass at 0.01 that becomes one at 0.1, both of Q 0.7071 and
unity gain at DC, here at a level of 0.5 and one gain shift), the fixed-point jump, the ramp at
48, 480 and 4,800 frames and the crossfade from the old state leave the output exactly where it
was in q15 and q31. The histories are the input's and the output's own past, and every row on
the way has unity gain at DC. (`asks`)

## R8. A crossfade from the old state is the jump, at twice the cost

A crossfade whose new cascade starts from the old one's joints carries the jump's transient into
the cascade it ends on. It wraps in 72 of 168 runs in q15 and 54 in q31, and 66 and 42 stay
wrong. Where the gain shift falls it asks for up to 164.5 FS. (`asks`, `recovery`)
