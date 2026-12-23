// Copyright 2026 Timothy Place
fun main() {
    val sender = GrinWriter { path, value -> path == "/channel/1/gain" && value == -6f }
    check(Mixer.set_channel_1_gain(sender, -6f))
    val unexpected = GrinWriter { _, _ -> error("Unexpected write") }
    check(!Mixer.set_channel_1_pan(unexpected, -6f))
    check(!Mixer.set_channel_1_pan(unexpected, Float.NaN))
    check(!Mixer.set_channel_1_pan(GrinWriter { _, _ -> false }, 1f))
}
