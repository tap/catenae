#!/usr/bin/env python3
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/midi): the sketch's checks against its header broken one way at a
# time. Each mutation replaces one passage of midi_sketch.h (the passage must occur once), builds
# host_check, trap_check, clock_threads and queue_threads over the copy (the last two under the
# thread sanitizer too), runs them and prints which caught it. A mutation no program catches is printed MISSED and the script exits 1.
#
#   python3 mutate.py --catenae /path/to/catenae --build /path/to/a/build/of/this/sketch [NAME...]
#
# --build is a build tree of this directory's CMakeLists.txt (README.md), for libcatenae.a and
# the generated config.h. Patterns after the audit's reviewer 3's, written again for the revised
# header, with the revision's own corrections added.

import argparse
import concurrent.futures as cf
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))

M = {
    # The helper.
    'tie_goes_to_later_queue': ('if (which == sizeof...(Caps) || f < at)', 'if (which == sizeof...(Caps) || f <= at)'),
    'merge_ignores_stamp': ('if (which == sizeof...(Caps) || f < at)', 'if (which == sizeof...(Caps))'),
    'passed_frame_not_late': ('late  = passed;', 'late  = false;'),
    'passed_frame_run_back': ('const std::size_t f      = passed ? done : static_cast<std::size_t>(d);',
                              'const std::size_t f      = passed ? 0u : static_cast<std::size_t>(d);'),
    'late_not_counted': ('src.late += late ? 1u : 0u;', 'src.late += 0u;'),
    'control_piece_from_start': ('piece<Chain>(cs, done, n)...', 'piece<Chain>(cs, 0u, n)...'),
    'key_cut_by_frames': ('? cd::call_facts<catenae::dynamic_extent, typename Chain::controls, C>::template k_width<C>\n                   : 1u;',
                          '? 1u\n                   : 1u;'),
    'whole_frames_unchecked': ('cd::check_always(in_views::whole(in), catenae::check::input_not_whole_frames);', ''),
    'lengths_unchecked': ('(check_length<Chain>(cs, frames), ...);', ''),
    'output_unchecked': ('cd::check_always(out_views::frames(out) >= Chain::max_outputs_for(frames), catenae::check::output_too_small);', ''),
    'latency_unchecked': ('cd::check_always(frames <= latency, call_above_latency);', ''),
    'key_checked_as_control': ('cd::is_key_view<C>::value ? catenae::check::key_length : catenae::check::control_length',
                               'catenae::check::control_length'),
    # The clock.
    'count_wraps_to_zero': ('const std::uint32_t n    = next == 0u ? 2u : next;', 'const std::uint32_t n    = next;'),
    'count_wraps_to_one': ('const std::uint32_t n    = next == 0u ? 2u : next;', 'const std::uint32_t n    = next == 0u ? 1u : next;'),
    'seqlock_no_recheck': ('if (cd::atomic_load_relaxed(st.published) == n)', 'if (true)'),
    'seqlock_first_form': ('if (cd::atomic_load_relaxed(st.published) == n)',
                           'if (cd::atomic_load_relaxed(st.published) - n < 2u)'),
    'clock_no_correction': ('frames -= 1u;', 'frames -= 0u;'),
    'clock_until_no_ceil': ('? whole + frac + 1u', '? whole + frac'),
    'clock_end_ignored': ('st.next_frame += frames;', 'st.next_frame += 0u;'),
    'behind_reading_unhandled': ('if (since < 0x80000000u)', 'if (true)'),
    'from_spec_takes_zero': ('if (spec.ticks_numerator == 0u', 'if (false && spec.ticks_numerator == 0u'),
    'whole_frames_dropped': ('return since * m_design.whole_frames_per_tick + fraction_since(since);', 'return fraction_since(since);'),
    'until_whole_dropped': ('const std::uint32_t whole = ticks * m_design.whole_frames_per_tick;', 'const std::uint32_t whole = 0u;'),
    # The queue.
    'drop_not_counted': ('cd::atomic_load_relaxed(st.dropped) + 1u', 'cd::atomic_load_relaxed(st.dropped) + 0u'),
    'push_overwrites_when_full': ('            return false;\n        }\n        st.ring', '        }\n        st.ring'),
    'pop_releases_relaxed': ('cd::atomic_store_release(st.tail', 'cd::atomic_store_relaxed(st.tail'),
    'push_publishes_relaxed': ('cd::atomic_store_release(st.head, head + 1u);', 'cd::atomic_store_relaxed(st.head, head + 1u);'),
    # The parser.
    'group_unrefused': ('if (d.group > 15u) {', 'if (d.group > 16u) {'),
    'F9_emitted': ('if (b != 0xF9u && b != 0xFDu)', 'if (b != 0xF9u)'),
    'FE_dropped': ('if (b != 0xF9u && b != 0xFDu)', 'if (b != 0xF9u && b != 0xFDu && b != 0xFEu)'),
    'F1_two_bytes': ('st.needed = 1u;', 'st.needed = 2u;'),
    'F6_not_sent': ('emit(packet{{0x10000000u | m_group | (0xF6u << 16), 0u, 0u, 0u}});', ''),
    'F0_ending_sysex_starts_none': ('                if (b == 0xF7u) {\n                    return;',
                                    '                if (b == 0xF7u || b == 0xF0u) {\n                    return;'),
    'status_cut_keeps_part': ('            st.status   = b;\n            st.needed   = data_bytes(b);\n            st.gathered = 0u;',
                              '            st.status   = b;\n            st.needed   = data_bytes(b);'),
    'F5_keeps_running_status': ('            if (b >= 0xF0u) {\n                // System common clears running status.\n                st.status   = 0u;',
                                '            if (b >= 0xF0u) {\n                if (b == 0xF5u) return;\n                st.status   = 0u;'),
    # The translation.
    'noteoff_velocity_lost': ('emit(packet{{out0 | (d0 << 8), scale_up(d1, 7, 16) << 16, 0u, 0u}});\n                return;\n            case 0x9u',
                              'emit(packet{{out0 | (d0 << 8), 0u, 0u, 0u}});\n                return;\n            case 0x9u'),
    'velocity0_kept_noteon': ('if (d1 == 0u) {', 'if (false) {'),
    'translation_drops_group': ('(head & 0x0F000000u) | 0x40000000u', '0x40000000u'),
    'pitch_bend_bytes_swapped': ('d0 | (d1 << 7)', 'd1 | (d0 << 7)'),
    'bank_forgotten_after_pc': ('const std::uint32_t valid = ch.bank_valid;', 'const std::uint32_t valid = ch.bank_valid; ch.bank_valid = 0u;'),
    'bank_msb_keeps_lsb': ('ch.bank_lsb   = 0u; // an MSB sets the LSB to zero (MIDI 1.0 p. 12)', ''),
    'bank_lsb_ignored': ('ch.bank_lsb   = v;', 'ch.bank_lsb   = 0u;'),
    'zero_ext_every_rpn': ('ch.param_lsb < 32u', 'ch.param_lsb < 128u'),
    'zero_ext_nrpn_too': ('(ch.param_kind == 1u && ch.param_lsb < 32u)', '(ch.param_lsb < 32u)'),
    'kind_change_keeps_have': ('ch.param_have = 0u;', 'ch.param_have = ch.param_have;'),
    'null_function_sent': ('(ch.param_msb == 0x7Fu && ch.param_lsb == 0x7Fu)', 'false'),
    'cc6_later_not_sent': ('                    send_parameter(ch, out0, 0u, emit); // a subsequent CC 6', ''),
    'cc6_held_at_new_number_lost': ('                    send_parameter(ch, out0, 0u, emit); // the last one has ended, its LSB 0', ''),
    'cc38_alone_lost': ('                if (ch.data_valid != 0u) {\n                    send_parameter(ch, out0, value, emit);',
                        '                if (ch.data_held != 0u) {\n                    send_parameter(ch, out0, value, emit);'),
    'valid_kept_at_new_number': ('ch.data_valid = 0u; // a new number: its CC 6 is to come', ''),
    'cc38_keeps_held': ('                    send_parameter(ch, out0, value, emit); // with the CC 6 held, or alone: a fine adjustment\n                    ch.data_held = 0u;',
                        '                    send_parameter(ch, out0, value, emit); // with the CC 6 held, or alone: a fine adjustment'),
}

# Each program: its source, the flags it is built with beyond the common ones, its arguments and
# its time. The two thread programs run under the thread sanitizer too, which reports an order
# relaxed that x86 would not show.
TSAN = ['-O1', '-g', '-fsanitize=thread']
PROGRAMS = {
    'host_check': ('host_check', ['-O2'], [], 120),
    'trap_check': ('trap_check', ['-O2'], [], 120),
    'clock_threads': ('clock_threads', ['-O2'], ['100000000'], 180),
    'queue_threads': ('queue_threads', ['-O2'], [], 120),
    'clock_threads_tsan': ('clock_threads', TSAN, ['2000000'], 300),
    'queue_threads_tsan': ('queue_threads', TSAN, [], 300),
}


def build_and_run(name, text, args, work):
    old, new = M[name]
    count = text.count(old)
    if count != 1:
        return name, 'PATTERN occurs %d times' % count
    d = os.path.join(work, name)
    os.makedirs(d, exist_ok=True)
    for f in os.listdir(HERE):
        if f.endswith(('.cpp', '.h')):
            shutil.copy(os.path.join(HERE, f), d)
    with open(os.path.join(d, 'midi_sketch.h'), 'w') as out:
        out.write(text.replace(old, new))
    flags = ['g++', '-std=c++17', '-ffp-contract=off', '-fno-exceptions', '-fno-rtti', '-pthread', '-I' + d,
             '-I' + os.path.join(args.catenae, 'include'), '-I' + os.path.join(args.catenae, 'examples'),
             '-I' + os.path.join(args.catenae, 'tools', 'probe'),
             '-I' + os.path.join(args.build, 'catenae', 'generated', 'include')]
    lib = os.path.join(args.build, 'catenae', 'libcatenae.a')
    handler = os.path.join(args.catenae, 'src', 'handler', 'trap.cpp')
    caught = []
    for program, (source, extra, pargs, timeout) in PROGRAMS.items():
        exe = os.path.join(d, program)
        sources = [os.path.join(d, source + '.cpp')] + ([] if source == 'trap_check' else [handler])
        r = subprocess.run(flags + extra + sources + [lib, '-o', exe], capture_output=True, text=True)
        if r.returncode:
            caught.append(program + ' (does not build)')
            continue
        try:
            r = subprocess.run([exe] + pargs, capture_output=True, text=True, timeout=timeout)
            if r.returncode:
                fails = [l[5:].strip() for l in r.stdout.splitlines() if l.startswith('FAIL')]
                if 'ThreadSanitizer' in r.stderr:
                    fails.append('a data race')
                caught.append(program + (': ' + '; '.join(fails[:3]) if fails else ''))
        except subprocess.TimeoutExpired:
            caught.append(program + ' (timed out)')
    return name, ('caught by ' + ' | '.join(caught)) if caught else 'MISSED'


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--catenae', required=True)
    p.add_argument('--build', required=True)
    p.add_argument('--jobs', type=int, default=os.cpu_count() or 4)
    p.add_argument('names', nargs='*')
    args = p.parse_args()
    args.catenae = os.path.abspath(args.catenae)
    args.build = os.path.abspath(args.build)
    with open(os.path.join(HERE, 'midi_sketch.h')) as f:
        text = f.read()
    names = args.names or list(M)
    missed = 0
    with tempfile.TemporaryDirectory() as work:
        with cf.ThreadPoolExecutor(args.jobs) as ex:
            for name, result in ex.map(lambda n: build_and_run(n, text, args, work), names):
                print('%-30s %s' % (name, result), flush=True)
                missed += result == 'MISSED' or result.startswith('PATTERN')
    print('mutate: %d of %d caught' % (len(names) - missed, len(names)))
    return 1 if missed else 0


if __name__ == '__main__':
    sys.exit(main())
