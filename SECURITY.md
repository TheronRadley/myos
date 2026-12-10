# Security Policy

## Project status

MyOS is an early-stage operating-system project. It is **not** production-ready
and does **not** yet provide a verified security boundary. This document records
the intended security model, current limitations, and reporting guidance.

## Security goals (project intent)

- Enforce kernel/user privilege separation (ring 0 / ring 3).
- Enforce memory isolation between processes via paging.
- Validate all user-supplied pointers and sizes at syscall boundaries.
- Avoid executing untrusted input in kernel context.
- Store credentials only as salted password hashes (never plaintext).
- Require cryptographic verification for packages and updates.
- Keep privileged operations auditable.
- Fail closed on security-relevant errors.

## Current limitations (honest)

- No user-mode process isolation is implemented yet.
- No syscall interface exists yet.
- No authentication, users, or permissions are implemented yet.
- No package signing/verification exists yet.
- No network stack exists yet (no remote attack surface from MyOS networking).
- The kernel currently runs as a minimal boot skeleton; it should be treated as
  experimental development code, not a trusted security boundary.

## Threat model (initial)

### In scope (as subsystems are implemented)

- Malicious or buggy user-space programs attempting privilege escalation.
- Invalid syscall arguments (bad pointers, sizes, integer overflows).
- Memory safety defects in kernel parsing/copy paths.
- Filesystem metadata/permission bypasses.
- Unsigned or tampered packages/updates.
- Network input parsing errors.

### Out of scope (for now)

- Physical attacker with hardware access.
- Side-channel attacks (Spectre/Meltdown-class hardening is a later concern).
- Secure boot chain enforcement beyond documented bootloader setup.
- Formal verification.

## Secure development rules

- Never trust user pointers without validation.
- Check integer arithmetic for overflow on sizes/offsets.
- Zero sensitive memory when practical.
- Do not log secrets, passwords, or private keys.
- Use constant-time comparisons for secret verification where relevant.
- Keep kernel attack surface small.
- Treat compiler warnings as actionable.

## Reporting a vulnerability

This is a development repository. If you discover a security issue:

1. Do not publish exploit details before a fix is available.
2. Open a private report to the repository maintainer (preferred) or a minimal
   issue that does not include weaponized exploit code.
3. Include: affected component, reproduction steps, impact assessment, and
   suggested mitigation if known.

## Security issue log

Security-relevant findings should be recorded in `docs/SECURITY_ISSUES.md` (to be
created when the first issue is tracked) with status and remediation notes.
