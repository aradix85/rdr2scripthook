//! Says one line through NVDA, in speech and in braille, when the mod loads.

use rdr2_wasm::{log, screen_reader};

const MESSAGE: &str = "Screen reader example: café";

fn initialize() {
    if !screen_reader::is_running() {
        log::warn("No screen reader is running");
        return;
    }

    // Replace whatever is being said, then send one text to both outputs.
    let spoken = screen_reader::cancel()
        .and_then(|()| screen_reader::speak(MESSAGE))
        .and_then(|()| screen_reader::braille(MESSAGE));
    if let Err(error) = spoken {
        log::error(format!("Screen reader call failed: {error:?}"));
    }
}

rdr2_wasm::entrypoint!(initialize);
