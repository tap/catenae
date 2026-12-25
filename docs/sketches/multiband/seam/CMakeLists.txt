# Copyright 2026 Timothy Place
#
# The seam's part of the sketch: its tests, and one workload that shows how a part counts.
# A part's own CMakeLists.txt is all a part adds to the build (../README.md).

sketch_add_tests(seam SOURCES test_bands.cpp test_nodes.cpp)

# The node tick over 64,000 frames at four sections, in float: the kernel's own frame's cost
# with its three nodes handed back, for a part to read its own rows against.
sketch_add_workload(seam seam_two_pole_f32 SOURCES workload.cpp DEFINITIONS SKETCH_SEAM_SVF=0)
# The same frames through catenae::svf of the same four sections, its one mixed output.
sketch_add_workload(seam seam_svf_f32 SOURCES workload.cpp DEFINITIONS SKETCH_SEAM_SVF=1)

# The whole seam in float, at build time and at run time: run on the host, and on an Arm board
# read by catenae's link-stage gate, which must find no software double in it; and the same image
# with one tangent in double, which the gate must refuse where double is software.
sketch_add_program(seam float_probe SOURCES float_probe.cpp RUN)
sketch_add_program(seam float_probe_with_double SOURCES float_probe.cpp DEFINITIONS SKETCH_PROBE_DOUBLE=1)
sketch_add_link_gate(seam float_probe)
sketch_add_link_gate(seam float_probe_with_double EXPECT_REFUSAL)
