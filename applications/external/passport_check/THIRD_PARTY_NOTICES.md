# Credits and third-party notices

The [MIT license](LICENSE) covers this project's original code and documentation. The software, public PKI objects, reference data and standards listed below retain their own terms. The organizations and researchers credited here do not endorse this application.

## Code included in the repository and FAP

**Mbed TLS v3.6.2** — Copyright The Mbed TLS Contributors.

The upstream files carry the SPDX expression `Apache-2.0 OR GPL-2.0-or-later`. This distribution uses the Apache-2.0 option. The original copyright headers and [upstream license text](vendor/LICENSE) are preserved. The source files listed below are unmodified. The build uses matching public headers from the Flipper SDK.

| Upstream path | Local path |
| --- | --- |
| [library/des.c](https://github.com/Mbed-TLS/mbedtls/blob/v3.6.2/library/des.c) | `vendor/des.c` |
| [library/sha1.c](https://github.com/Mbed-TLS/mbedtls/blob/v3.6.2/library/sha1.c) | `vendor/sha1.c` |
| [library/sha256.c](https://github.com/Mbed-TLS/mbedtls/blob/v3.6.2/library/sha256.c) | `vendor/sha256.c` |
| [library/common.h](https://github.com/Mbed-TLS/mbedtls/blob/v3.6.2/library/common.h) | `vendor/common.h` |
| [library/alignment.h](https://github.com/Mbed-TLS/mbedtls/blob/v3.6.2/library/alignment.h) | `vendor/alignment.h` |
| [include/mbedtls/error.h](https://github.com/Mbed-TLS/mbedtls/blob/v3.6.2/include/mbedtls/error.h) | `vendor/mbedtls/error.h` |
| [include/mbedtls/platform.h](https://github.com/Mbed-TLS/mbedtls/blob/v3.6.2/include/mbedtls/platform.h) | `vendor/mbedtls/platform.h` |

## Research and public data

- **Hanno Böck** reported the affected document signers. The [published certificate index](https://github.com/hannob/passportcerts/blob/main/README.md) supplied the 58 serial numbers and SHA-256 fingerprints in `data/incident.csv`. The [public DSC fixture](https://github.com/hannob/passportcerts/blob/main/fermat/CDS_DZHZB0140029-14-20160504081945.crt) is used as `tests/public_dsc.pem`. No private keys are included.
- **China Passport Country Signing Certificate** issued [CRL 13834](https://pkddownload2.icao.int/CRLs/CHN.crl), distributed by the ICAO Public Key Directory. `data/CHN.crl` is the 2026-11-29 snapshot. The live URL changes over time.
- **Bundesamt für Sicherheit in der Informationstechnik (BSI)** distributed the public Chinese CSCA certificate used to check the CRL signature in the [German Master List](https://www.bsi.bund.de/SharedDocs/Downloads/DE/BSI/ElekAusweise/CSCA/GermanMasterList.zip?__blob=publicationFile) dated 2026-12-03. Only the selected public certificate is stored as `data/csca.der`.
- **ICAO** published the [logical data structure](https://www.icao.int/publications/documents/9303_p10_cons_en.pdf) and the [security mechanisms and BAC test vectors](https://www.icao.int/publications/documents/9303_p11_cons_en.pdf) used for interoperability tests.

The snapshot generator pins the exact input file hashes. It emits serial numbers, issuer metadata and certificate fingerprints. The app does not bundle any individual passport's EF.SOD.

## Interoperability and development

- **Flipper Devices and contributors** maintain the [official firmware and SDK](https://github.com/flipperdevices/flipperzero-firmware/tree/1.5.1), [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and the [mobile app](https://github.com/flipperdevices/Flipper-iOS-App). The [Type B activation code](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/lib/nfc/protocols/iso14443_3b/iso14443_3b_poller_i.c#L143-L149) and [STMicroelectronics' ATTRIB example](https://www.st.com/resource/en/user_manual/um1084-cr95hf-development-software-stmicroelectronics.pdf#page=80) helped diagnose a compatibility issue.
- **gmrtd contributors** documented the `id-data` encoding found in a [Chinese EF.SOD test case](https://github.com/gmrtd/gmrtd/blob/main/document/sod_test.go#L200). That fixture was used for local testing and is not distributed in this repository.
- **Yangyu Chen (cyyself)** developed [PassportChecker](https://github.com/cyyself/PassportChecker), a related independent mobile project.
- The [development dependencies](requirements-dev.txt) include [cryptography](https://github.com/pyca/cryptography), [PyCryptodome](https://github.com/Legrandin/pycryptodome), [Unicorn](https://github.com/unicorn-engine/unicorn) and [pyelftools](https://github.com/eliben/pyelftools). These tools run on the build host.
