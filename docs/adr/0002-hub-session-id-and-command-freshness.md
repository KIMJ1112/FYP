# ADR 0002: Hub session ID and command freshness

- Date: 2026-12-09
- Status: Open implementation gate; no wire fields changed

## Context

The V1 wire contract requires a nonzero random `boot_id` per boot and says a command's `ttl_ms` is its remaining lifetime. The STM32 control path currently checks the request TTL from Hub receipt through the local ControlTask queue. The current Hub startup has no configured random source or persistent boot counter, and the Bridge/Cloud path does not yet convert the cloud envelope's UTC expiry into a remaining Hub TTL.

A factory unique ID alone would be stable across resets and cannot distinguish a previous boot. A receive-relative TTL alone does not measure how old a packet became before it reached the Hub. CRC and a packet sequence number do not authenticate a sender or establish packet age.

## Decision

Do not treat a derived STM32 unique ID as a random session ID, and do not claim replay protection across Hub resets. Before remote ON can be enabled with calibrated limits, define and test a session-ID source and an expiry path that rejects delayed packets across Bridge/cloud queues. Keep the current uncalibrated ON rejection in place.

## Minimal revision to evaluate

Choose one source for a per-boot session identifier (reviewed entropy source or persistent boot counter with documented power-loss behavior). Carry enough freshness context for the Hub to verify a command against its current boot and monotonic clock, or have a trusted Bridge validate an authenticated UTC expiry before forwarding and decrement the remaining TTL. Then regenerate all C/Python/TypeScript contract outputs and add delayed, duplicated, and post-reboot command tests. Do not repurpose existing header fields silently.

## Consequences

The current wire contract remains unchanged until the design is selected. UART packet validation and safe default behavior can proceed, but full remote command freshness and cross-reset replay guarantees remain open. Record measured clock availability and power-loss behavior in the hardware evidence before enabling the path.
