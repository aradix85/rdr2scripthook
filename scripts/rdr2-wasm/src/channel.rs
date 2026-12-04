//! A local request channel for tools outside the game.
//!
//! The mod must ask for it in `mod.toml`:
//!
//! ```toml
//! [permissions]
//! channel = true
//! ```
//!
//! The host then serves the named pipe `\\.\pipe\rdr2scripthook.<mod directory>`
//! to local clients. A client writes one line and reads one line back; what
//! the lines mean is up to the mod.

use crate::ffi;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Error {
    /// A reply contained a line break, or the host could not read guest memory.
    InvalidArgument,
    /// The manifest does not grant `[permissions] channel = true`.
    NotPermitted,
    NotOpen,
    /// The pipe could not be created, for instance because it already exists.
    OpenFailed,
    /// No request is waiting for a reply; its client may have gone.
    NoPendingRequest,
    InvalidMessage,
    Host(i32),
}

fn status(value: i32) -> Result<(), Error> {
    match value {
        0 => Ok(()),
        value => Err(error(value)),
    }
}

fn error(value: i32) -> Error {
    match value {
        -2 => Error::InvalidArgument,
        -3 => Error::NotPermitted,
        -4 => Error::NotOpen,
        -5 => Error::OpenFailed,
        -6 => Error::NoPendingRequest,
        value => Error::Host(value),
    }
}

/// Opens the mod's channel. Opening an open channel does nothing.
pub fn open() -> Result<(), Error> {
    status(unsafe { ffi::channel_open() })
}

pub fn close() {
    unsafe { ffi::channel_close() }
}

/// Takes the next request line, without its line break. Every request taken
/// must be answered with [`reply`] before the client can send another. Take
/// one per tick: the next can arrive within the same tick.
pub fn poll_request() -> Result<Option<String>, Error> {
    let length = unsafe { ffi::channel_poll(std::ptr::null_mut(), 0) };
    if length == -1 {
        return Ok(None);
    }
    if length < 0 {
        return Err(error(length));
    }

    let mut bytes = vec![0u8; length as usize];
    let copied = unsafe { ffi::channel_poll(bytes.as_mut_ptr(), bytes.len() as i32) };
    if copied != length {
        return Err(error(copied));
    }
    String::from_utf8(bytes)
        .map(Some)
        .map_err(|_| Error::InvalidMessage)
}

/// Answers the request taken last with one line.
pub fn reply(text: &str) -> Result<(), Error> {
    if text.len() > i32::MAX as usize {
        return Err(Error::InvalidArgument);
    }
    status(unsafe { ffi::channel_reply(text.as_ptr(), text.len() as i32) })
}
