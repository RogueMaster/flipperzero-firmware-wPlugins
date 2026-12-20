# HF dual-credential bench capture

`iclass_dual_credential_trace.log` records the Picopass read of the dual credential.
`iclass_seos_session_trace.log` records the later Picopass and 35-bit Seos reads.
Both came from the Seader development trace on 2026-12-20. They include complete
chunked SAM APDUs and Picopass RF frames. They are bench credentials, not customer
captures.

The host tests use the captured Picopass READ4 blocks to exercise SIO assembly,
the captured SAM NFC commands to exercise the HF response parser, and the final
SAM PACS BIT STRING values to exercise production credential decoding. These
tests do not yet replay the full ordered SAM/card conversation through Seader.
Seos challenge bytes originate in the SAM and card exchange. A full session
replay must provide the recorded responses at that transport boundary instead
of substituting a host random number generator.
