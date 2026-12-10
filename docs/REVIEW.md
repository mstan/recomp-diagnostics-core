# Standard developer review facade

`recomp-diagnostics-core::review` is an opt-in target separate from the recorder
and normal core. Default builds contain no review facade. Set both
`RECOMP_DIAGNOSTICS_BUILD_PURPOSE=developer` and `RECOMP_DIAGNOSTICS_REVIEW=ON`
to build it. Enabling review with player purpose is a configuration error.
Consumers must gate these settings and their callback source on their own
developer purpose; never select by Debug/Release alone. Optimized development
builds are supported. Do not link this target into a player executable.

This implements review protocol v1: UTF-8 JSON lines on loopback TCP, port zero,
bounded messages, endpoint-file discovery, hello/status/prepare/pause/resume/
capture/quit. It reuses diagnostics_server.c; no extra socket implementation,
background state mutation, recorder or UI dependency is introduced.

Supply `RecompReviewConfig` from review_server.h. Create the instance only after
the owner's normal launcher Play path starts the runtime. Without
RECOMP_REVIEW_ENDPOINT_FILE it is inert. Children inherit that variable and
RECOMP_REVIEW_SESSION, so endpoint PID is the runtime PID, not the launcher's.
Creation errors must be reported; do not claim a connected or prepared session.

Poll on the engine owner thread, including while paused and preparing. Callbacks
must not destroy/reenter the server. `prepare_case` accepts/enqueues work and
reports its real completion through status. `at_launch` preparation is managed
by the engine using RECOMP_REVIEW_CASE, rather than an in-process prepare call.
Call `recomp_review_prepare_from_env` after Play and before route/state setup to
decode that envelope with the shared parser and invoke the same prepare callback.
It creates no socket and is inert without a review endpoint environment. String
and unsigned-integer argument helpers keep callback bindings free of private
JSON parsers. An invalid launch envelope or refused callback is an explicit error.
Advertise reprepare only when in-process prepare is available. Keep state/build
guards and title-specific setup in the engine/title hooks.

Resume must release scripted buttons, touch and pointer overrides before
reporting live input. Capture writes PNG: default presented view is the complete
player-visible composition; optional capture_views allow top/bottom screens.
No input injection command is added to this protocol.

Quit replies drain before request_quit runs. That callback requests the engine's
ordinary shutdown; it must not exit/destroy the server inside the callback.
No disconnect, elapsed timer or failed request changes gameplay or terminates a
process. Endpoint files remain as session evidence; do not treat a stale file
alone as proof of ownership. The client also verifies process creation identity.

`recomp_review_example` is an explicit, excluded-from-all synthetic provider
for exercising the native transport, not a game, engine adoption or human Pass.
It uses the real facade and supplies a single synthetic pixel for capture.
