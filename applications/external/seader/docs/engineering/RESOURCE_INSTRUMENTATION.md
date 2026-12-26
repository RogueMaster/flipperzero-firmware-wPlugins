# Resource and crash instrumentation

`SEADER_RESOURCE_INSTRUMENTATION=1 ufbt` enables development-only sampling. Normal builds omit
it. The disabled form is inline and empty, so it adds no calls, storage, vector-table changes,
or runtime cost.

`SEADER_TRACE_LOG=1 ufbt` independently enables detailed trace logging. It is also omitted from
normal builds. Both switches must be requested explicitly when needed for diagnosis.

The development build samples at app, worker, plugin, and read lifecycle boundaries. It
reports peak heap use, the firmware's minimum-ever free heap, and minimum free stack. The latest
sample also remains in the global `seader_resource_crash_context` for a connected debugger.

`SEADER_RESOURCE_TRANSITION_LOG=1 ufbt` enables sampling and also logs free heap, largest contiguous free block,
minimum observed largest block, and stack margin at each boundary. This additional measurement
and logging are compiled out when the option is absent. Compare values before feature entry and
after exit; a large total free heap cannot compensate for a small contiguous block.

The crash hook requires a separate `SEADER_ENABLE_RESOURCE_CRASH_HOOK` define. It is disabled:
installing the RAM vector table caused an immediate launch HardFault on the attached Flipper.
This keeps the 512-byte vector copy and the hook code out of the current build. Sampling still
works, but a fault follows the firmware handler and leaves no Seader crash record. Once the hook
is repaired, it can write one compact record to `RTC->BKP19R` and reset through
`NVIC_SystemReset()`.

`BKP19R` is outside the firmware-owned `BKP0R` through `BKP7R` range, but it is still not an
application-owned API. Using it is an intentional development-build tradeoff; the production
build must keep the instrumentation define disabled.

On the next Seader launch, `SeaderRes` logs the previous record and clears it:

- fault: 1 HardFault, 2 MemManage, 3 BusFault, 4 UsageFault
- checkpoint: 1 app start, 2 app ready, 3 worker start, 4 worker stop, 5 UHF load,
  6 UHF ready, 7 UHF unload, 8 app stop, 9 SAM screen, 10 HF load, 11 HF unload,
  12 read begin, 13 read end, 14 relock result, 15 USB reader transition
- `heap_min` is retained in 256-byte units
- `stack_min` is retained in 16-byte units

The live final report uses byte precision. Retained values are deliberately quantized so fault
type, checkpoint, heap, and stack fit in one 32-bit backup register.
