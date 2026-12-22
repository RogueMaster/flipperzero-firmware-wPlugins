<!-- SPDX-FileCopyrightText: Mistial Dev -->

<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Flipper apps

Follow [the Flipper integration guide](../../docs/flipper.md).

- Pin the slim release under `lib/tiny_crypto_c`. Copy one preset's generated
  headers and manifest together into the app root.
- Load `tc_flipper.fam` from `application.fam`. Pass its defines to the app
  and each plugin. Keep explicit library sources and `cincludes=["."]`.
- Rebuild with `ufbt -c`, `ufbt lint` and `ufbt`. Check APPCHK, size and
  stack use before submitting a new catalog version.
