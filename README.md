# recomp-diagnostics-core

Current licensing and the grant for existing owner contributions are documented in [LICENSE-SCOPE.md](LICENSE-SCOPE.md).

Engine-neutral diagnostics transport and replay writer extracted from working engine machinery. The server binds loopback, owns bounded nonblocking line framing, and advertises registered commands. Engines supply owner-thread callbacks for pause/resume, memory, input and screenshots; no guest state is inferred here. Replies retain the existing line protocol. Each server owns its connection buffers.

The existing bounded replay worker retains its checkpoint/text/frame-hash container, recoverable backpressure and sticky errors. Hosts supply build/image/settings identity in the header and opaque checkpoint bytes. ReplayHash is a host-local diagnostic fingerprint, not a cryptographic identity. The later engine adapter must expose diagnostics and recording as a visible mod, recording enabled by default while preserving saved choices. This package does not change any consumer or claim replay determinism until integration.

CMake builds `recomp-diagnostics-core::core`; CTest exercises loopback framing/registration/reconnect and actual asynchronous replay files. Threadless WebAssembly retains the donor's explicit unavailable-writer result.

The unified transport preserves qualified raw-line profiles, configurable
request/response bounds, Windows exclusive loopback ownership, up to eight
independent clients, binary-safe output and per-client reply completion. The
default remains one client with the original framing limits. Replay profiles
retain Hashed64, Genesis32 and Snes32 formats and their bounded queue defaults.

`recomp_diagnostics/session.hpp` adds one recording-session owner. Its named
GBA profile retains 600-frame/360-segment history with a 256 MiB checkpoint
budget and recoverable overflow followed by a new checkpoint. Its GB profile
retains 600-frame/360-segment history with a 64 MiB disk budget, 16 MiB queue,
and explicit stop-and-warning overflow. Configured smaller limits remain
available. Checkpoint serializers, typed inputs, hash regions and replay
codecs belong to engine adapters.

Both profiles use the existing ReplayWriter worker. Blob encoding, pruning,
logs and atomic report publication reserve bytes in the same queue; no second
worker or unbounded job list is created. Shutdown drains accepted work without
a time cutoff. Reports read only registered diagnostic files and accept
sanitized metadata, opaque checkpoints and screenshots from callers. They do
not discover original images, profile files or native saves. Recording's
visible mod and persisted on/off setting remain the consumer's UI contract.
# Opaque native recorder profiles

`recomp_diagnostics/opaque_writer.hpp` owns a single bounded worker and up to
32 declared opaque streams. Immutable native codecs run on that worker;
the provider owns admission, file handles, periodic flush, error state and drain.
The C facade is in `opaque_writer.h`. Existing replay, Session and mailbox APIs
are retained.

| Profile | Queue | Admitted stream data | Other existing limits |
| --- | --- | --- | --- |
| PSP | 16 MiB / 4096 queued rows; in-flight bytes remain charged | 64 MiB events / 216000 frame records | 64 MiB artifact / 192 MiB private session; retain existing sessions |
| Dreamcast | 1 MiB; release bytes at dequeue | 64 MiB aggregate across four streams | Separate 64 MiB attachment partition; four owned sessions |
| PS2 | 4096 queued events | Charge actual encoded bytes | 32 MiB session with 4096-byte final reserve; four owned sessions |

The writer enforces queue, admitted-data, encoded-write and attachment limits.
The PSP adapter uses `ArtifactBudget` at its existing manifest boundary for
per-file and total artifact validation. PS2 supplies the native seed/identity
byte count when opening streams; encoded writes share the remaining budget,
and its native final status uses the reserved space. Declared artifact/session
profile values do not impose an additional implicit per-stream limit.

Native seed formats, event codecs, guest callback timing and export allowlists
remain in adapters. Opaque files and attachments are private by default; this
API creates no report export. The shared history owner validates a complete
allowlisted tree before removing files, preserves unknown/reparse/protected
content, and supports an exclusive, non-waiting admission-directory lifetime.

## Segmented trace byte profile

`recomp_diagnostics/session_c.h` is the C interface to that session owner, for
engines written in C. `recomp_diag_session_streaming_profile` is the streaming
Hashed64 profile (600-frame text segments, 360 retained, 256 MiB checkpoint
budget, 16 MiB queue, stop with the reason on overflow); the segment suffix is
configurable (`extension`, default `.replay`). Sidecar destinations are
suffixes of each segment's path; eviction removes a segment with its `.state`
file and sidecars. `snapshot_raw` writes the segment's one checkpoint as the
whole `.state` file without an `S` record. All paths and environment values
are UTF-8 on every platform (`recomp_diag_prepare_folder`, `recomp_diag_getenv`).

`recomp_diagnostics/json_command.h` is the JSON line-command layer engines put
on the server's raw handler: request field readers, `{"id","cmd"}` parsing,
`ok`/`err` replies, a command table and the `help` listing. Replies match the
NES engine's existing protocol byte for byte.

`recomp_diagnostics/trace_writer.h` supplies a single-producer byte-ring profile
for complete opaque rows. Its default 4 MiB queue, 8192-byte row bound, four-byte
per-row charge and release-after-copy policy preserve the qualified SNES trace
contract. The provider owns the worker, periodic flushing, numbered CSV segments,
retention, first-error state and accepted-prefix drain. Admission does not allocate,
lock, wait or access files. Close joins after the producer has stopped.

Engines retain row schemas, guest observations and optional host clock/sleep
hooks. This profile is separate from the opaque multi-producer recorder because
that recorder's event ownership and queue accounting differ. It changes no
recording visibility or saved-choice policy in a consumer.

## Used by

Public repositories that pin this core as a submodule today:

- [ndsrecomp](https://github.com/RetroPortingToolKit/ndsrecomp) — Nintendo DS
- [psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp) — Sony PlayStation
- [snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp) — Super Nintendo
- [cdirecomp](https://github.com/mstan/cdirecomp) — Philips CD-i
- [gbarecomp](https://github.com/mstan/gbarecomp) — Game Boy Advance
- [gbcllr](https://github.com/mstan/gbcllr) — Game Boy / Game Boy Color
- [nesrecomp](https://github.com/mstan/nesrecomp) — NES
- [segagenesisrecomp](https://github.com/mstan/segagenesisrecomp) — Sega Genesis / Mega Drive
- [smsggrecomp](https://github.com/mstan/smsggrecomp) — Sega Master System / Game Gear
- [vbrecomp](https://github.com/mstan/vbrecomp) — Virtual Boy
- [wiillr](https://github.com/mstan/wiillr) — Nintendo Wii
- [xboxllr](https://github.com/mstan/xboxllr) — original Xbox

---

<p align="center">
  <sub><b>R.A.I.D. — Retro AI Development</b> · a Discord for AI-assisted retro reverse-engineering, decomp &amp; recomp</sub>
</p>

<p align="center">
  <a href="https://discord.gg/Ad9BwSzctP"><img src=".github/raid-discord.png" alt="Join the Retro AI Development (R.A.I.D.) Discord" width="200"></a>
</p>
