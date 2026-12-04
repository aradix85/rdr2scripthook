//! Answers every request on the mod's local channel with the request itself.

use rdr2_wasm::{channel, event, log};

fn initialize() {
    if let Err(error) = channel::open() {
        log::error(format!("Could not open the channel: {error:?}"));
        return;
    }

    // One request per tick: a client that answers fast can otherwise keep a
    // draining loop busy until the tick's fuel runs out.
    event::add_tick_callback(|| {
        if let Ok(Some(request)) = channel::poll_request() {
            if let Err(error) = channel::reply(&format!("echo {request}")) {
                log::error(format!("Could not reply: {error:?}"));
            }
        }
    });
}

rdr2_wasm::entrypoint!(initialize);
