# SAGCO AArch64 W^X Code-Publication Lab REV001

## Hypothesis
Native AArch64 code versions can be constructed independently, made RX,
and published to concurrent readers using a C11 release/acquire function pointer
without pausing reader threads. This is **not** in-place instruction patching.

## Threat model and invariants
- Never map a page RWX.
- Only publish a fully generated, cache-synchronized, RX page.
- Do not alter an executing instruction or reclaim a page while readers use it.
- Instruction words: 0x52800540 (movz w0,#42), 0x5280a720 (movz w0,#1337), 0xd65f03c0 (ret).
- No network calls, process injection, privilege escalation or arbitrary code loading.
- Failure to obtain RX memory fails closed; no bypass is attempted.

## Run
sh run.sh

## Limits
This tests two immutable code versions switched via an atomic function pointer.
It does not establish safety of concurrent arbitrary instruction patching.
Zero unexpected values in one run is not a proof about all hardware or schedulers.

[executed on device: localhost (178c0fac-f168-48e7-8b43-b4a009310c4d)]