# Security policy

## Supported versions

This project is an experimental macOS graphics kernel extension. Use the
latest explicitly qualified release for the documented hardware and OS.
Development branches, CI artifacts and unqualified release candidates are
not stable releases. Keep a known-good bootable EFI and recovery path.

## Reporting a vulnerability

Prefer the repository's private vulnerability reporting feature, if enabled,
under Security → Report a vulnerability. Otherwise contact the maintainer
privately through a trusted project communication channel. Do not post exploit
details, credentials, Apple binaries or identifying machine data in a public
issue. A public issue may describe a non-sensitive symptom and affected
version without reproduction material that exposes users to harm.

Include the exact commit/build identifier, macOS build, GPU PCI ID, minimal
safe reproduction and relevant sanitized logs. Do not test a suspected
kernel memory corruption or hang on a production machine; stop and use the
known-good recovery EFI.

The maintainer reviews findings, reproduces when safe, prioritizes actual
impact, develops a targeted correction, validates the exact candidate with
the project's security and stability gates, and coordinates disclosure.
No fixed response or resolution SLA is promised. Scanner results and
host fixtures are not proof of absence of vulnerabilities or physical
hardware correctness.
