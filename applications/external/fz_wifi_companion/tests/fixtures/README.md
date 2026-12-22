# Security-profile fixtures

`security-profiles.txt` is the identical 38-case synthetic corpus used by
`wifi-cap2hashcat/tests/security_profiles.rs`. `test_validation.c` consumes the
same raw 802.11 bytes, timestamps, expected profile and structural outcome.
Each positive profile has M1/M2 and M2/M3 coverage; negative cases exercise
descriptor mismatches, conflicting profiles, unknown/vendor suites and AKMs.

Regenerate with `wifi-cap2hashcat/tests/fixtures/generate_security_profiles.py`
and copy the resulting text file unchanged. See that project's fixture README
for cryptographic provenance and the public synthetic password. Do not substitute
private captures. LF-normalized SHA256:
`8c5950898f996ce7859d8b4a8e030cae56a8d3206dd6a96ec7649184aedbb59b`.
