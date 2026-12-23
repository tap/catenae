// Copyright 2026 Timothy Place
mod mixer;

fn main() {
    let sender = |path: &str, value: f32| path == "/channel/1/gain" && value == -6.0;
    assert!(mixer::set_channel_1_gain(sender, -6.0));
    assert!(!mixer::set_channel_1_pan(|_, _| panic!(), -6.0));
    assert!(!mixer::set_channel_1_pan(|_, _| panic!(), f32::NAN));
    assert!(!mixer::set_channel_1_pan(|_, _| false, 1.0));
}
