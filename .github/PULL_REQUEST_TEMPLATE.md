> [!IMPORTANT]
> **Please target the `dev` branch instead of `main`.**
>
> DMK supports multiple keyboard models and hardware revisions, including different HHKB variants. The maintainer does not have access to every supported variant, so changes need testing by community members on real hardware before they can be considered for release.
>
> The `dev` branch is used for integration and community testing. Changes should reach `main` only after sufficient validation.

## Summary

Describe what this PR changes and why it is needed.

## Affected areas

Select all that apply:

- [ ] HHKB Pro
- [ ] HHKB Studio
- [ ] Other keyboard
- [ ] DMK core
- [ ] Docs

> [!NOTE]
> If this PR modifies **DMK core**, please keep the **KISS** principle in mind: any new functionality that can be implemented as a module should be implemented as a module rather than added to the core.

## Type of change

- [ ] Bug fix
- [ ] New feature
- [ ] Other (refactoring, performance, maintenance, etc.)

## Testing

**Tested on:**

- Keyboard model: <!-- e.g. HHKB Professional HYBRID Type-S; N/A for host-only tests -->
- Hardware variant / revision: <!-- e.g. ANSI / JIS, PD-KB800BS -->
- MCU / platform: <!-- If applicable -->
- Firmware branch / commit: <!-- If applicable -->

**Verification performed:**

- [ ] Tested on physical hardware
- [ ] Firmware builds successfully
- [ ] Automated tests pass
- [ ] Not tested

**Test results:**

Describe the tests performed and their results. Include relevant measurements, logs, or screenshots. If not tested, explain why and what needs verification.

## Not verified / Known limitations

List untested keyboard variants, remaining issues, potential regressions, or known limitations. Explicitly state when hardware testing was not performed.

## Related issues

<!-- Link related issues, e.g. Closes #123. Remove if none. -->
