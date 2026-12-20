# Development workflow

- Start with captured hardware vectors. Record the complete SAM and UHF exchange and the tag's starting and final public/private state. Use the test credential for raw captures; do not add another credential's diversified password without authorization.
- Turn each observed success or failure into a munit regression before changing the business logic. Include both public-start and private-start Monza QT reads, relock failure, and recovery.
- Keep only vectors consumed by tests. Run the host coverage and vector inventory gates in CI; never skip a vector to make a gate pass.
- Use `HardwareExerciser` and its host scripts to automate direct SAM and UHF experiments. Use `SEADER_USB_TEST_MODE=1 ufbt` and `tools/seader_usb_test.py` to automate Seader on the device with the PC between its virtual serial ports and the physical SAM and UHF UARTs. Replay vectors through Seader without forwarding them to hardware.
- The USB test bridge is a development build feature. Keep its source and behavior out of normal builds. Check both build modes.
- Treat RAM, stack, and FAP size as design constraints. Reuse bounded buffers where ownership and lifetimes make it safe. Pass buffers with explicit offsets and lengths, as in Java Card code, instead of copying whole objects through each layer.
- Put functionality with a distinct lifecycle in a separately loadable and unloadable plugin. Unload it when inactive; do not retain a second copy of shared logic.
- Prefer existing tiny-crypto-c functions over new cryptographic implementations. Review changes for duplicated logic and safely reusable buffers before committing.
- Before every commit, run `ufbt format`, run the relevant munit and build checks, and obtain an adversarial review of the diff. Resolve its findings before committing.
- Pull requests must disclose AI use and name the model used. Describe the tests actually run, distinguishing host replay, device replay, and physical hardware results.

When interacting with Cloudflare, use the cf CLI unless the project has a Wrangler configuration file.

Do not prefix branches, tags, commits, pull requests, or identifiers with `agent` or `codex`.
