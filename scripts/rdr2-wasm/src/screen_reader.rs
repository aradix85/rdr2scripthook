//! Speech and braille through the NVDA controller client.
//!
//! The host loads `nvda/nvdaControllerClient.dll` from beside the runtime. A
//! missing library is not an error for the runtime: every call here then
//! reports [`Error::ClientNotLoaded`].

use crate::ffi;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Error {
    /// The controller client library was not found beside the runtime.
    ClientNotLoaded,
    /// The text was not valid UTF-8 inside guest memory or was too long.
    InvalidArgument,
    /// The controller client's own status, usually because NVDA is not running.
    Client(i32),
}

fn status(value: i32) -> Result<(), Error> {
    match value {
        0 => Ok(()),
        -1 => Err(Error::ClientNotLoaded),
        -2 => Err(Error::InvalidArgument),
        value => Err(Error::Client(value)),
    }
}

/// True while the controller client is loaded and reaches a running NVDA.
pub fn is_running() -> bool {
    unsafe { ffi::screen_reader_is_running() != 0 }
}

/// Queues text behind whatever NVDA is saying. Call [`cancel`] first to replace it.
pub fn speak(text: &str) -> Result<(), Error> {
    if text.len() > i32::MAX as usize {
        return Err(Error::InvalidArgument);
    }
    status(unsafe { ffi::screen_reader_speak(text.as_ptr(), text.len() as i32) })
}

/// Stops speech immediately.
pub fn cancel() -> Result<(), Error> {
    status(unsafe { ffi::screen_reader_cancel() })
}

/// Shows text on the braille display as a transient message.
pub fn braille(text: &str) -> Result<(), Error> {
    if text.len() > i32::MAX as usize {
        return Err(Error::InvalidArgument);
    }
    status(unsafe { ffi::screen_reader_braille(text.as_ptr(), text.len() as i32) })
}
