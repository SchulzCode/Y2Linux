//! Complete local upload and indexing from a standalone native application.
#[cfg(target_os = "linux")]
mod linux;

#[cfg(target_os = "linux")]
fn main() -> Result<(), Box<dyn std::error::Error>> {
    linux::run()
}

#[cfg(not(target_os = "linux"))]
fn main() {
    eprintln!("This example needs Linux and the Y2Linux local media socket.");
    std::process::exit(1);
}
