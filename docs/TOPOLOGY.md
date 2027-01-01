# Topology

How the Grid becomes a world rather than a process: one authoritative server, thin clients in two
roles today, creatures' Programs as plugged-in libraries, and a User who so far only visits (where it
is all going is [VISION.md § The Long Arc](VISION.md#the-long-arc)). This document assigns every
responsibility to a block and justifies each assignment with a named industry practice or a named
disaster it avoids.

The evidence behind it is a five-part audit of shipped-MMO practice — server authority, protocol
and replication, client and spectator architecture, networked audio, and the programmable-creature
lineage from Core War through Screeps — archived as research briefs 11 to 15 in
`AiQuokkaWannabe/research-archive/`, outside this repository by the same convention `TODO.md`
records for earlier research. This file carries the conclusions; the briefs carry the citations in
full.

Everything below is built unless it says otherwise, and the split this document planned has happened: the protocol
library grew in its own repository (`link`), because the wire between two repositories should
live in neither; Master Control moved to its own (`master-control`) and took the simulated world
with it, the flagship deleting its copy in the same movement. This repository is the Grid as it
is perceived - the renderer, the senses, today's two client roles - and the record of who owns
what is [The four repositories](#the-four-repositories).

---

## The shape

Three operating-system processes and one loaded library, all on one machine for now:

```text
                       Master Control
                (the world server; pure cmd,
                 deviceless, authoritative)
                     /              \
          custom protocol      custom protocol
                   /                  \
   TronGrid Lite, spectator    TronGrid Lite, creature host
   (host:port --window:        (host:port --program <name>:
    window + speakers,          headless, GPU senses,
    free-flight camera)         one Program DLL loaded)
                                        |
                                   rc-worm.dll
                              (the Program; its own Qt 6
                               GUI for control and
                               senses telemetry)
```

The world server is **Master Control** — capitalised as the being it is on the Grid, exactly as
Program and User are; `master-control` in lower case names only its repository. The film's tyrant,
redeemed by good engineering: it holds authority so that every Program's world is fair.

The User floats through the Grid with a window and speakers and owes the world nothing. The
creature host is a senses-and-Program terminal with no window at all. The server is the world. A
Program's own GUI — the worm's Qt telemetry — belongs to the Program and shows only what the
creature senses, which is exactly why the spectator exists: someone has to be able to see the worm
crawl.

**There is deliberately no `--connect` flag** (the owner's ruling, 2026-08-20). Once the world
lives in Master Control, connection is not a feature a client opts into — it is what the client
*is*. The role flags already say everything: `--window` means "I watch the world", `--program`
means "I host this creature in the world", and both imply the wire. A client that cannot reach
Master Control refuses loudly — *"no Master Control at its address — is it running?"* — and
exits; there is no silent local fallback, because a fallen server would then look exactly like
an empty world. Where the authority lives is providable but is not a flag
at all (the owner's ruling): the address is the plain positional argument —
`TronGridLite host:port --window` for the User's view, `TronGridLite host:port --program <name>`
for a creature host. Where the world is comes first; what you are there comes second. Left out,
it defaults to `127.0.0.1:LNK_DEFAULT_PORT`, so the local training constellation needs no
ceremony at all. The port is a contract constant (`LNK_DEFAULT_PORT`, the owner's
choice: **30702**, from JA-307020 — Tron's own program designation in the 1982 film, trimmed to
sixteen bits — because the port is the doorway into the Grid and Tron is the security program
who guards the system; landing in `lnk_protocol.h` with the spectator etape), one number both
ends compile in. A default and only a default: the positional already carries any host and any
port a User fancies, and Master Control will take its own listening choice the same way. For now every address is localhost and the deferred security tier stays deferred,
by the owner's word; one day the same positional carries an address anywhere in the world, and
handing it one is the conscious act that pulls the trust stance's trigger — encryption,
identity and the rest become due at that moment, not before.

The whole command line stays deliberately small, by the same ruling: the positional address,
one role — `--window` (or `--replay <disk>`, the same view of a recorded world, and `--mute` to
silence its ears), `--program <name>` to act or `--watch <name>` to observe through a body.
For either kind of creature host, a positive `--ticks N` limits the run to N calls delivered to
the Program. Omit the option or use `--ticks 0` to stay until the world ends. The
utilities include `--version` (the Grid version and the protocol version it was built for), `--verbose` for a chattier log, `--list-gpus` and
`--list-programs` to see what a machine offers, `--gpu <index>` to overrule device scoring, and
`--debug`, the serverless static inspection of the stage, which spawns its own window and never
loads a Program. The development modes — the three verifies, the recorder, the benchmark — are
this repository's own tooling and owe the simple surface nothing.

The one surviving serverless view — today's static
inspection of the stage, no creatures, no tick — is `--debug` (the owner's ruling):
`TronGridLite --debug` spawns its own window, loads no Program and needs no world, the stage
alone so the rendering can be debugged; `--window` is always the live view, and demands one.

**To train an AI animal, four things run as three processes**: the animal's DLL, two TronGrid
Lite instances — one `--window` for the User, one `--program` hosting the DLL — and Master
Control. The DLL is the fourth thing but not a fourth process: it lives inside the host, one
per instance. The strict minimum is three of the four — the world ticks whether or not anyone
watches, so the spectator attaches and detaches without the animal ever noticing, which is
exactly the property SourceTV's observers bought.

Drawn small, this is the kernel of the [grand vision](VISION.md#the-long-arc): Master Control
keeping one world in sync for every client, each creature's host and, one day, each User's own.
Every block grows into its eventual role without re-architecting because authority is placed
correctly from the first commit.

## The doctrine

**The server is the man.** Tim Sweeney's phrase (Unreal networking architecture, 1999) and Raph
Koster's law ("the client is in the hands of the enemy" — hard-earned at Ultima Online) say the
same thing from two directions: the server's state is the only state, and clients submit
*intents*, never results. The audit's strongest single finding is that this project's existing
lifecycle already obeys the doctrine more strictly than several shipped MMOs — WoW historically
trusted client movement and fought speedhacks with surveillance for two decades; FFXIV accepts
client-reported positions; this Grid accepts ten floats of desire, sanitises them, clamps them,
and computes everything else itself. That is not a compliment to be enjoyed; it is a property to
be preserved. The audit found the failure pattern behind every client-trust disaster surveyed —
Ultima Online's dupes, The Division's god-modes, GTA Online's decade of griefing, Fall Guys'
flying beans — to be the same sentence: *state the server accepted rather than computed*.

**Intents in, world out, and the uplink stays narrow.** A creature's entire influence on the world
is `desired_forward_speed`, `desired_turn_rate`, `vocalisation_strength` and `joint_targets[7]` —
forty bytes since the servos arrived, of which a body uses only the actuators it declared. The
audit names this the design's strongest security property, the same asymmetry EVE's ESI API ships:
rich sanctioned reads, minimal sanctioned writes. Every future widening of the uplink passes
through the same sanitise-and-clamp discipline or does not happen.

**Under GPL, the client is honest by convention; the server is honest by construction.** A GPL
client can be modified by anyone — that is the licence working as intended — so client-side
enforcement (WoW's Warden, sealed clients, attestation) is technically void and philosophically
wrong here. All integrity lives in what the server sends and what it accepts. The open-source RTS
communities' concession that lockstep plus open clients makes information cheats socially rather
than technically regulable is the controlling precedent: *the client cannot hold secrets, ever* —
so the long-term lever is sending less, not hiding better.

## Who owns what

| Responsibility | Block | Why — the practice or the disaster |
|---|---|---|
| Physics, contacts, ground truth | Master Control | The authoritative-server doctrine (Sweeney, Koster); every client-physics failure surveyed (Fall Guys, The Division) |
| Poses, velocities, actuators of record | Master Control | Exclusive write access per entity (the SpatialOS formalisation) |
| The tick counter, as u64 | Master Control | Sim time derived as `tick × dt`, never float-accumulated; the tick-indexed log is the replay |
| Action validation (sanitise, clamp, dedupe by tick, sender-owns-creature) | Master Control | The host's copy is convenience; the server's copy is the law. Battlecode's meter exploits show the validator itself needs adversarial tests |
| The RNG of record | Master Control | Synchronised seeds were mandatory even in 1500 Archers; client entropy never enters the world |
| The action log and the state log | Master Control | StarCraft/Factorio (input replay) and Overwatch/SourceTV (state-stream replay) — both, because inputs pin the binary while state survives version drift |
| Tick pacing against the wall clock | Master Control | dt is sacred; the wall clock is the degree of freedom. On overrun, later ticks run late — simulation time never stretches (EVE dilates, Minecraft skips, Screeps floats; all chose "never bend dt") |
| Session join/leave, rez-time model intake and re-validation | Master Control | `copyValidatedModel`'s logic runs where the roster-of-record lives; a model blob is the one variable-size client input — the Dark Souls III RCE shape — so its caps and index checks are server-side law |
| GPU sense rendering (eyes, irradiance) | creature host | The hardware is there; senses are advisory input to the local Program, never reported upstream as fact |
| Acoustic sense synthesis (ears, calls) | creature host | Host-side today by the same delegation — with the deviation honestly recorded below |
| Calling `program_tick`; the DLL's whole lifecycle | creature host | One DLL per process (the existing `ProgramLib` guard becomes the process boundary); BWAPI's entire competitive history ran its bots in-process on the operator's own machine |
| The worm's control/telemetry GUI | the Program (Qt, its own thread) | A Program's window is its own business — the Grid provides nothing |
| Rendering the world; the free-flight camera | spectator | Presentation is the canonical delegation; the camera never replicates |
| Interpolation buffer (2–3 ticks) | spectator | Source's `cl_interp` canon scaled to 32 Hz; without it, 32 Hz state under a high-refresh renderer visibly steps |
| Audio rendering (speakers) | spectator | The industry split: replicate events, render sound client-side (Overwatch's "play by sound"); see [The spectator](#the-spectator) |
| Prediction, reconciliation, lag compensation | **nobody yet** | They exist for a human's reflexes in the loop across a network. rc-worm's panel puts a human in the loop today, on one machine, where there is no latency to hide; whether the long arc's avatars bring that trigger is open (see [Deferred, with triggers](#deferred-with-triggers)). A pure spectator interpolates; a creature senses authoritative state, full stop |
| Persistence, accounts, encryption, interest management | **nobody yet** | Deferred with written triggers — see [Deferred, with triggers](#deferred-with-triggers) |

## One tick, across the wire

The existing lifecycle survives networking almost untouched, because its two properties were
accidentally network-shaped from the start:

1. **Master Control** steps physics for the whole roster from the actions staged last tick
   (`stepBody` is already a free function of a creature and the ground), then broadcasts
   `TICK_STATE`: every creature's pose, velocity and actuators, tick-stamped.
2. **Every client** receives the settled world — the network delivering exactly what
   `SensesSource::beginTick` has delivered in-process since the calls landed: the roster physics
   has finished with.
3. **The creature host** updates its stage, renders its creature's senses from authoritative
   tick-N state (never interpolated — a Program fed fabricated poses is the divergence class the
   audit warns about) and calls `program_tick`. Only an acting host sends `ACTIONS`. It drains the
   wire again before tagging the intent for the next known world step. A watcher keeps its body
   and answers `PING` with `PONG` without sending an intent.
4. **Master Control** accepts actions through a published window: an `ACTIONS` tagged for tick T
   is accepted while `T ∈ [N, N+1)` relative to the tick N being stepped — stale intents lose to
   newer ones (latest wins, deduplicated by creature and tick), and an intent tagged for a far
   future tick is refused outright rather than queued, because an interval rejects both
   directions of nonsense where "latest with tick ≤ T" rejected only one. Every acceptance and
   every refusal is logged with *which tick the intent actually applied to* — the field that
   lets a replay distinguish an on-time action from a late-and-shifted one. One grace, because
   it is not a loss: the piggyback on a stream's very first `ACTIONS` names the tick the
   creature stepped before any word could have reached it (a host learns of a tick from its
   telling), and is recorded as `before_first_intent`, never as a refusal.

**A watcher deliberately sends no actions.** It rezzes one passive body and receives the
same rows, sounds and letter as an acting host. The host discards any requests its Program
writes. There is no earlier intent to repeat. See [the watcher example](WATCHING.md).

**In acting mode silence has two authors** (the owner's
ruling, 2026-08-21 — the audit found briefs 12 and 14 disagreeing and the distillation had
silently picked a side):

- **A silent Program in an acting host** — one that writes nothing into its zeroed `TglActions` — has *said*
  something. Its host sends an explicit zero intent. The body's actuators and the world's
  physics determine its response. No network rule may overwrite an intent a Program expressed.
- **A silent network** — a missing `ACTIONS` where the host's connection still lives — has said
  *nothing*, and the world must not fabricate a brake the Program never asked for. Master
  Control re-applies the last accepted intent for up to `LNK_ACTIONS_REPEAT_TICKS` (one tick —
  the Overwatch/Rocket League answer: repeat the last input, never stall, never rewind), then
  falls to zeroed coast. Loss is further minimised at the source: **every `ACTIONS` message
  carries the previous tick's intent piggybacked beside the current one** — Tribes repeated its
  moves across datagrams for exactly this reason — so a single lost or late message costs
  nothing at all, and the acceptance dedupe is idempotent by construction so the redundancy is
  free to process. Redundant on today's TCP, which never loses; load-bearing the day the UDP
  trigger fires, and adopted now because a message layout is cheapest to widen before anyone
  speaks it.
- **A dead host** — keepalive silence past the published threshold, or a closed connection — is
  a third thing: see the liveness rule below. Its creature falls to the neutral reflex (zeroed
  intent) and *stays embodied*.

**Why this much rigour about loss** (the owner's word, 2026-08-21): this is an embodied-AI
project, and repeatability is the product. A creature learns against the world's published
rules, so every intent that reached the wire must either reach the world or be *refused on the
record* — silent loss is a corrupted experience for a learning creature, and a replay that cannot
say what happened to an action cannot explain the world it reproduces. Resend, repeat, and log
the verdict; never merely drop.

The one-tick action delay this implies is not a compromise: it is the staged-actions contract the
ABI has documented since physics landed, and it is the 1500 Archers insight (schedule commands for
a future turn and latency vanishes into the schedule) at a one-tick horizon. At 32 Hz on
localhost, a round trip of well under a millisecond hides inside a 31.25 ms budget; the honest
risk is the host's own sense-render-plus-inference time, which gets an instrument, not an
assumption. If misses ever become non-rare, the published rule changes once, for everyone, to a
constant "sense at N, apply at N+2" — a fixed sensorimotor delay is learnable by a creature, a
jittery one is noise.

## The protocol

Custom, binary, and built with this repository's existing disciplines — because the audit found
that the places protocols actually fail are the places this codebase already has mechanisms for.

- **Transport, v1: TCP, one connection per client, `TCP_NODELAY` on both ends, one coalesced
  write per tick.** WoW, EVE, FFXIV and Minecraft all shipped worlds on plain TCP; Minecraft is
  the exact scale-point precedent (tiny payloads, 20 Hz, authoritative server). At roughly 2 KB
  of world state per tick — a dozen creatures at 188 bytes each since every row carried the chain
  (protocol v7) and every pose its pitch (v11) — the entire server broadcast is ~72 KB/s, still
  two orders of magnitude below where the delta-compression and reliability machinery of Quake 3
  and Source earns its keep. The famous WoW/Nagle/delayed-ACK pathology is avoided by
  construction: NODELAY plus one write per tick.
- **But UDP semantics at the message layer, from day one.** Every message self-contained and
  tick-stamped; nothing means anything by its position in the stream; the server executes the
  *latest* actions with tick ≤ T and discards stragglers, so TCP's eventual delivery can never
  inject stale intent. When a measured trigger fires — internet loss making motion stutter
  through retransmit stalls, or human piloting over the internet — the transport swaps to the Gaffer
  stack (sequence/ack/ack-bits, actions repeated across datagrams as Tribes repeated its moves,
  ≤1200-byte datagrams) without the messages above it changing. Three connect-time rules are
  recorded now so they are not reinvented under pressure on that day: an unverified source gets
  a challenge-response with a server salt before anything else; no response is ever larger than
  the request that provoked it (Quake 3's `getstatus` amplified 24.5× and became a DDoS tool);
  and the server allocates *nothing* for a source it has not verified (Factorio's pre-verification
  connect state was spoofable, and spoofable allocation is a remote memory bill).
- **Framing**: `u16 length | u8 type`, little-endian, then a fixed-width no-padding POD payload —
  the ABI's layout discipline extended to the wire, with the same static-assert pinning. The
  receiver validates length against the *exact* size for the type — not merely under a maximum —
  *before* any copy, and before even asking the socket for the payload bytes: the audit's
  protocol postmortems (Dark Souls III's remote-code execution, CS:GO's pre-auth overflows) all
  lived in parsers that trusted a length field. The read loop treats TCP strictly as the byte
  stream it is — split and coalesced segments are the normal case, never a surprise (Minecraft's
  canon) — and an unknown type or a wrong length earns a logged disconnect, never a skip: a
  skipped message leaves the stream desynchronised, which is a quieter failure than a hangup.
  This is the one part of the protocol that is gold-plated on day one, localhost or not, because
  it is correctness, not security theatre. The one large variable-size input — the rez-model
  blob — is additionally parsed in a single pass, no re-scanning, because hand-rolled parsers
  are this project's policy and an accidentally quadratic one cost GTA Online six-minute loads
  for years.
- **Keepalive is a contract, with numbers**: an end that has heard nothing for one second sends
  `PING`; an end that has heard nothing for ten seconds declares the peer dead and reaps the
  connection — LAN-sane figures inside the shipped norms (Gaffer's 5 s, Source's 30 s,
  Minecraft's 20–30 s), published as header constants exactly as the port is, because a timeout
  only works when both ends compile in the same one. Reaping is what makes the dead-host
  liveness rule fire deterministically rather than whenever the OS notices.
- **Minimal flood posture from day one** (the owner's ruling, 2026-08-21, siding with the
  programmable-creature brief over the deferral): a per-connection cap on messages processed per
  tick, and a high-water mark on the per-connection write buffer beyond which the connection is
  declared dead rather than the buffer grown — because a runaway *local* host floods exactly as
  well as a remote one, and an unbounded buffer is an allocation the peer controls. Real rate
  limiting stays deferred with the security tier.
- **Handshake**: magic, then a protocol fingerprint produced by the same fingerprint tooling that
  guards the ABI header; mismatch earns a human-readable refusal and a closed connection —
  refusal, not negotiation, exactly as `tglGetProgramVTable` behaves.
- **Messages**: `HELLO`/`WELCOME` (identity, tick rate, current tick), `REZ` (a creature's
  identity, descriptor and render model — client to server at hosting time, server to everyone on
  spawn and to every late joiner), `TICK_STATE` (the full world, every tick, every client — no
  deltas, no acks, no area-of-interest at this scale), `ACTIONS` (current intent *and* the
  previous tick's intent piggybacked — see the silence rules), `EVENT` (tick, kind, the source
  creature, position, strength — tick-stamped notifications, never load-bearing state: without
  the kind a spectator cannot choose a sound, without the source it cannot attribute one),
  `PROPRIOCEPTION` (the owner's letter — the body's feel, to the one host that owns it),
  `REFUSED` (the world's letter to the one host whose `REZ` it did not honour — the tick, the
  creature, and the reason by name: owned, full, crowded, bounds; protocol v8, 2026-08-27 —
  until then a host learned of a refusal only by never hearing its body relayed),
  `DEREZ`, `PING`/`PONG`, `BYE`.
  Late join is not a special case: `WELCOME`, the `REZ` of every live creature, then the next
  `TICK_STATE` — Quake 3's gamestate-then-snapshots in one code path. A spectator is a client
  that never sends `ACTIONS`, **and Link's own server half refuses `ACTIONS` arriving from a
  spectator-role connection** (the owner's ruling, 2026-08-21): the CS:GO coaching bug's lesson
  is that spectator privilege is enforced where the authority lives, and enforcing it inside the
  one shared wire implementation means the rule cannot drift between consumers. Observers fall
  out of the broadcast for free, which is the SourceTV insight.
- **Proprioception is a letter, not a broadcast (ruled 2026-08-22, protocol v5).** `TICK_STATE`'s
  rows carry pose, velocity, yaw rate and the voice — enough for a spectator, not enough for a
  creature host: filling `TglSenses` also needs the specific force, whether the feet are on the
  ground, and the tick's contacts (the audit's codebase brief read the exact list out of
  `GridSensesSource::fill`). The earlier plan grew the rows; the ruling instead adds a
  **host-addressed `PROPRIOCEPTION` message** — tick, creature, specific force, grounded, and
  up to `max_contact_count` contacts, each a point on the body, an impulse, a world normal, a
  depth and a slip velocity (since protocol v6, Etape 5) — sent by Master
  Control **only to the connection that owns the creature**, every tick, after that tick's
  `TICK_STATE`. Three reasons. A body's feel is private: nobody else can use it, and two hundred
  and fifty rows times sixteen contacts would multiply the snapshot for no one. It is the first
  message that is *composed per subscriber*, and the per-subscriber send loop was built as
  exactly that seam — interest management arrives as a second filter beside this one, not as
  a redesign. And it keeps the spectator honest: a spectator never receives it, so it can never
  be tempted to simulate from it. The direction is strict — server to host only; Link's own
  server half treats a `PROPRIOCEPTION` frame arriving *at* the server as the same protocol
  violation as `ACTIONS` from a spectator. `REZ`'s caps have three names — vertex count,
  triangle count, *material count* — plus index-range checks, the material cap being the one
  that guards the shared slot space below; and `WELCOME` carries a world-definition fingerprint
  beside the protocol's (both landed in protocol v4): the Grid's geometry and material table
  are compiled into both ends, one index space with two homes, and a slot-count mismatch
  mis-shades and mis-sounds *silently* — a handshake refusal is the only honest failure for
  build skew.
- **The rotation sense travels in the letter (ruled 2026-11-04, protocol v14).** Beside the
  specific force the letter carries `angular_velocity`, the rate the semicircular canals read,
  radians per second in the same body frame at the same head, composed by Master Control from
  the yaw and pitch the head actually turned through over the tick; the codec refuses a
  non-finite one. Until v14 the Grid filled it itself from the rows' yaw rate, the one body
  sense the host still derived (PERCEPTION.md § Imperfection at the body's own senses); now it
  copies all three axes and derives nothing.
- **The world's reflection attenuation travels in `WELCOME` (ruled 2026-11-03, protocol v13).** One number,
  `reflection_attenuation` in [0, 1]: the fraction of radiance and of acoustic energy a surface returns at each
  specular bounce. It is the same number for the Grid's surfaces and for every creature's body (the owner's ruling,
  kept simple on purpose). Until now every surface was a lossless mirror, optically (MATERIALS.md) and acoustically
  (`acoustics.hpp`), so a riser showed and echoed a full-strength second world and a body could not tell a wall from
  open space; this reopens `acoustics.hpp`'s recorded choice to leave absorption out, for perception rather than
  for a measured loss. **Master Control owns it** - `--reflection-attenuation` and `--config` set it, the input log's
  header records it so Clu re-simulates with it - and it is **not** part of the world-definition fingerprint, which
  stays the compiled geometry: `HELLO` is sent before a client could know a value the server chose at launch.
  Instead `WELCOME` carries the value, every client adopts the server's (creature host, spectator, and a `--replay`,
  because the Disk records `WELCOME`), and the codec refuses a `WELCOME` whose value is non-finite or outside [0, 1].
  The default is **0.9**: about what a polished aluminium mirror returns of visible light. One number cannot also be a
  hard wall's acoustic return (about 0.98), and it errs towards walls being perceived. It is a hyperparameter the
  lab may set; what it costs and moves is measured in the PR that applies it (tron-grid-lite#177).
- **A non-finite float is a malformed frame, in every message (ruled 2026-11-03, protocol v13).** The codec already
  refused NaN and infinities in most messages; `ACTIONS`, `EVENT` and `WELCOME` were the exceptions (link#56). They
  are refused there too, so a peer that sends one is hung up on like any other malformed frame. Master Control's
  sanitise-and-clamp stays the path into the world for everything finite - range, bounds, denormals - and keeps its
  adversarial tests. The same bump makes `lnk_protocol.h`'s language guard and its stated standard agree.
- **One structural rule bought from the Screeps lineage**: the broadcast is per-subscriber
  filterable from day one. Not filtered — v1 sends everyone everything — but the code path is
  "compose this subscriber's view", not "write the one global buffer to all sockets", so the day
  sense-integrity triggers fire (below), interest management is a filter dropped into an
  existing seam rather than a protocol redesign.
- **Two logs on the server, both nearly free**: the state log (the exact broadcast bytes — a
  replay viewer is a client whose socket is a file, the Overwatch/SourceTV architecture, and it
  keeps working across sim changes) and the input log (seed, config, every accepted action —
  Factorio-style deterministic re-simulation), with a periodic state hash in the log so replay
  divergence is detected rather than trusted. This is Etape 16's hash, promoted to the world.
  The details that make the logs worth having, from the audit: the state log opens with a
  header — the protocol fingerprint and the run's start metadata — because a replay file that
  cannot say which wire it speaks is unreadable after the first protocol change; at roughly
  55 MB per hour, rotation and retention are a day-one concern, not an afterthought; each
  input-log record carries *which tick the action actually applied to* (the fourth field —
  without it a replay cannot tell on-time from late-and-shifted), and refusals are logged
  too — an action that existed and was refused is exactly the datum "every accepted action"
  throws away. When the periodic hash ever disagrees, the report is a server-versus-replay
  state diff with floats serialised as hex — a hash says *that* two worlds diverged; only the
  diff says *where*, and only hex makes the diff readable.

### The chain

The owner's ruling (2026-08-26): a worm is a chain of icosahedra joined spike to spike, and it
undulates. Protocol v7 carries it, and the division of labour follows the doctrine above:

- **The Program authors the chain** in its render model — how many segments wear the mesh
  (`segment_count`, the head counted, at most eight) and how far apart their origins sit along
  the head's path (`segment_spacing`). The joint between two segments is the mesh's own: a stub
  on each of the two spikes that meet, so no joint geometry travels.
- **Master Control places it.** The head is the one rigid body physics steps, exactly as before.
  Every trailing segment is *kinematic trail*: a ring of the head's past poses per creature,
  sampled by distance, fixed at rez and hashed whole, and each segment stands one spacing
  further back along that path, facing the way the path runs there. Segments touch nothing; the
  contacts are the head's. *That was the chain until the third ruling*: since master-control
  #41 the chain is articulated and solved - see [The undulation propels](#the-undulation-propels)
  below - and the sentence that once stood here, that a trail is not the trigger for the
  deferred rigid-body solver, is retired: a creature whose body is articulated was the trigger,
  and the worm is one.
- **`TICK_STATE` carries a pose per segment** in every row — a fixed array of seven after the
  head, so rows stay a copy-by-count and the Disk's reader never learned a variable stride; the
  slots beyond a chain are zero and a nonzero one is refused, because a tick's bytes are hashed.
- **The Grid draws the mesh once per segment**, consecutive instances sharing one hierarchy, and
  a creature's own senses see through the whole chain of its body, tail included. The senses stay
  on the head; a Program is told nothing of where its tail is. (Touch has spread since: from
  movement 5 every segment's contacts reach the Program, in the head's frame, beside what its
  joints report - see [The undulation propels](#the-undulation-propels).)

### The scrape

The owner's second ruling (2026-08-26): *as it undulates, the sharp spikes of the icosahedra
scrape against the Grid floor, and the worm hears itself.* Two halves, same division of labour:

- **Master Control undulates the trail and sounds the scrape.** The undulation is authored motion
  and says so: a lateral wave laid over the recorded path, fixed to the path by arc length the way
  a real undulator's track is fixed to the ground, its amplitude a function of the head's speed and
  hashed as state; the trail is walked along the wavy path pivot to pivot - each segment a rigid
  rod a spacing long from nose tip to tail tip, consecutive rods sharing a tip - so the joints are
  joined at one point wherever the path bends. (The owner's report, 2026-08-28: walked by arc
  length and faced along the tangent, two tips met only on a straight run; and rc-worm's body
  puts its two tips exactly on its axis, where the world's pivots are.) Every trailing segment, dragged across the floor as the trail moves, scrapes by the
  head's own scratch rule - its drag speed against the load the head stands with - an `EVENT` of
  kind scratch from the floor under it. A worm of eight walking is eight scratches a tick, each at
  its own place. No wire change: the scratch kind already existed for the head's slides.
  *That was the world's half until the third ruling*: since then the world authors no undulation,
  for the wave is the Program's gait ([The undulation propels](#the-undulation-propels)), and each
  trailing segment still scrapes by its own drag over the tick, against the load the body stands
  with, sounded from the floor under it.
- **The Grid delivers every scratch to every creature ear** - the scraper's own included, which is
  the point - through the same delivery a call takes, seeing through the scraping body's own hull.
  A scratch deposits energy in the ear's bins and **never a discrete arrival**: it is the Grid's one
  sustained source, noisy and modulated by the gait, with no sharp onset to time, so a creature can
  detect it and cannot range it - the asymmetry the acoustics rule already names as physically
  correct, now the ears' behaviour rather than a remark. The creature host reads the world's
  scratch `EVENT`s beside each tick's rows, translates a hosted body's wire identity to the one
  the stage keys its instances by, and hands the tick's scratches to the senses whole; the
  spectator's ears, which already played scratches, are unchanged.

## The spectator

A playout buffer with a camera and speakers — and deliberately nothing more. The audit's
watch-item is the temptation to let a spectator "smooth things out" by simulating locally; that
is the rubber-banding class, and the answer is the discipline every observer system shipped:
interpolate buffered truth, hold the last pose on starvation, never invent.

- **Motion**: a snapshot ring buffer keyed by server tick; render 2–3 ticks in the past
  (62–94 ms — Source's canonical comfort zone, sized to survive two lost packets); linear
  interpolation of positions, shortest-arc for yaw. No prediction — a spectator has no avatar,
  so there is nothing to predict. The window path grows the same movable-instance machinery the
  senses pass already has, plus a world-generation term in its redraw gate, both long
  anticipated in the code's own comments. *Built so far*: the live view blends one telling deep —
  the depth localhost TCP actually needs, where delivery jitter is microseconds — and the ring
  deepens to this section's figure when the UDP trigger fires; the playout clock then also
  learns the discipline that keeps such a buffer level over a long session: slew it against the
  arrival cadence by at most half a per cent, never step it — a stepped clock is a visible hitch
  at every correction, and an unslewed one drains or floods the buffer by drift alone. If
  smoothing beyond the buffer is ever wanted, extrapolation is capped at one tick and then
  holds — Source caps `cl_extrapolate` at a quarter second because prediction error grows
  without bound (Fiedler's demonstration: cubes sinking through floors and springing back).
- **Sound**: the Grid finally reaches the User's ears, and the ABI's no-auralisation clause
  survives intact — because auralisation was refused on the *creature* path, and the spectator
  is presentation. The server replicates acoustic *events* (a call: tick, position, strength;
  the hum: ambient state), and the spectator synthesises audibly — the exact split Overwatch's
  "play by sound" and Halo's replication design ship. Rendering is parametric, not convolution:
  the acoustic model's energy-per-band impulse responses have no phase, and the shipped
  precedent for exactly this data shape is Microsoft's Project Acoustics — bake physics, drive
  cheap runtime parameters (onset delay from the first-arrival bin, gain from direct energy,
  per-band weighting, an exponential tail from the decay). Output is a hand-rolled WASAPI
  shared-mode renderer — Windows-SDK-only, zero dependencies, an honest 500–800 lines — with
  Bencina's real-time rules as law on the audio thread: no locks, no allocation, no I/O,
  silence-fill on starvation, events crossing on a preallocated ring. Pings are synthesised
  wavetables, the hum a procedural oscillator bank; no assets, no files. **Doppler is in from
  the start** (the owner's ruling, 2026-08-21 — realism now, not later): the broadcast already
  carries every creature's velocity, so the spectator pitch-shifts each event's synthesis by the
  radial speed between source and camera — parametric like everything else, and still never a
  second simulation. HRTF and spectator-side occlusion remain the deferred luxuries. The same
  ruling reaches the creature's ears through the acoustic model itself: discrete arrivals grow
  sub-bin interaural onsets (direction) and radial velocity (Doppler) — ACOUSTICS.md § What a
  Creature Ear Needs carries the extension, landed as ABI v6. One rule above all of it: **spectator audio
  derives from replicated events and parameters, never from a second acoustic simulation** — the
  tempting move of running the acoustic gather spectator-side with the camera as listener is a
  second implementation of world physics that can drift, and drift between what a creature heard
  and what the User heard is a bug nobody would ever find.
- **Two permissions the protocol grants the server, written down so nobody builds their
  absence**: a client holding `TICK_STATE` rows for a creature whose `REZ` it has not yet
  processed draws a visible placeholder and never disconnects (Source's `error.mdl` convention —
  an unknown body is a rendering question, not a protocol violation); and a late joiner simply
  misses the acoustic events that were in flight before it arrived (GOTV behaves the same) — the
  server owes history to its logs, not to its joiners.
- **The CS:GO coaching bug is the standing warning**: spectator privilege is a server-enforced
  role, not a client UI state. The spectator connects as a role that cannot submit actions, and
  the eventual mitigation ladder (below) filters *host* feeds while spectator feeds stay full —
  the Screeps split, where spectators see everything and code sees only what its senses deliver.

## The creature host

TronGrid Lite headless: no window, no swapchain, a GPU for eyes, the host acoustics for ears, and
exactly one Program DLL — the existing one-library-per-process guard maturing into the topology's
scaling law: more creatures, more host processes, one Program each.

- Senses come from authoritative tick-N state only. The host never interpolates, extrapolates or
  predicts on the sense path.
- The pipeline budget — receive, stage, render senses, run the Program, send actions — is
  to be instrumented against the 31.25 ms tick, with a miss counter surfaced per host (not built
  yet: the host has no timing instrument today). The
  pass/fail line has a number: about 29 ms end to end, because a host that completes inside it
  is bitwise-indistinguishable in timing semantics from a local run. Misses fall under the
  silence rules above — the network repeats briefly, then the creature coasts; never stall the
  world, never rewind.
- The Firefox "Lorentz" insight arrives free of ABI changes whenever wanted: a supervisor that
  relaunches a crashed host is crash isolation without security isolation, and it is the cheap
  90% of what process isolation ever buys here — since the accepted risk is the owner's own
  machine, per the Ardour precedent that in-process plugins are a defensible choice when you own
  the deadline. The supervisor's partner is a **watchdog timeout on the `program_tick` call
  itself**, because a Program *hang* is likelier than a Program crash and is otherwise a host that
  stalls silently while the server coasts its creature forever; and when either fires, the
  crash report names the DLL as the author of the fault, not the host that carried it.
- **The sense spec is fixed server-side, per species.** Sensor resolution, field of view, ray
  and bounce budgets are dictated by Master Control's normative spec (version-pinned like the
  acoustic model), never chosen by whatever GPU a host happens to carry — otherwise hardware
  inequality becomes a fairness axis, and a bigger card buys sharper eyes when it must only ever
  buy faster thinking.
- The worm's Qt GUI runs inside the DLL on its own thread, as always planned; the host neither
  knows nor cares.

## Master Control's mechanics

The heartbeat's own laws, recovered from the briefs before the first line of server code — each
one a mechanism behind a sentence this document already had, or a behaviour it had nowhere.

- **The pacing mechanism, not just the sentence.** A fixed-dt accumulator against the wall
  clock, with a clamp on the maximum ticks stepped per iteration (Fiedler's canon): without the
  clamp, one long stall makes the loop "catch up" in an unbounded burst, which is the spiral of
  death the overrun sentence exists to close. And falling behind is *loud* — an overrun counter
  and a Minecraft-style "can't keep up" log line — because a server chronically 8% late must
  never look identical to a healthy one.
- **Liveness indifference.** A dead host's creature drops to the server-side neutral reflex
  (zeroed intent), **stays embodied and stays vulnerable**; the world never waits for a host,
  and `DEREZ` is the word for a *leave*, never for a crash. Screeps is the precedent: a broken
  script's empire persists, decays and remains attackable. The alternative — dropping the body
  on disconnect — makes crash-looping an escape hatch and a griefing verb at once.
- **Intents are requests, and conflicts resolve server-side.** Every Program runs against the
  settled, immutable snapshot of tick N (the two-stage pipeline Screeps ships); when two intents
  contend for the same outcome, Master Control resolves the conflict deterministically and logs
  the resolution. Creature-creature contact exists now - the separating-axis pass in Master
  Control's physics, pairs in id order - and the sentence is what it obeys.
- **The RNG of record has substreams.** One master seed, and per-creature substreams derived
  from it — so one creature's draws are independent of roster order and of how many neighbours
  exist, and admitting a newcomer does not perturb every incumbent's randomness. Client entropy
  never enters the world.
- **The floating-point environment is pinned in the build, from day one.** Strict FP modes, no
  fast-math, fused-multiply-add contraction pinned, and libm transcendentals treated with the
  suspicion the flagship already documents (no two libms agree in the last bit; AMD and Intel
  differ on `sin`/`cos`/`tan`) — because the replay claim rests on the server's build, and a
  build flag is nearly free on day one and unpayable after logs exist.
- **Determinism dies at hidden state — the audit's checklist.** No iteration over unordered
  containers anywhere in the simulation; no cache that lives outside the hashed state; nothing
  recomputed at load that could differ from what was saved (Factorio's actual specimens: a
  serialiser changing Lua iteration order, and a cached value recalculated on load).
- **Identities are traceable.** Creatures and models carry identities an audit can follow —
  Ultima Online caught its duplication bugs by seeding items with traceable hashes — costing
  nothing now, and becoming the only way to *notice* the duplication class if persistence ever
  lands.
- **Contacts are exact, because the world is planar.** The owner's observation (2026-08-22):
  the Grid and every creature are made of triangles and squares only — no curved surface exists
  anywhere — so every contact is a closed-form point-, segment- or polygon-against-plane test,
  and the contact *time* against a plane is a root of the same polynomial the ballistic closed
  form already solves. Master Control therefore built, once `REZ` carried real geometry:
  **continuous (time-of-impact) contacts of the creature's hull against the world's planar
  faces** (the riser crossing as an exact root), and **Separating-Axis contacts between
  creatures using the convex hull of each `REZ` mesh**, built once at rez in a fixed vertex
  order - its Etape 5, done. Two lessons stand behind the
  wording. *Welded*, because a square split into two coplanar triangles grows an interior edge,
  and a body sliding across that edge meets a spurious edge normal — the ghost-collision class
  PhysX and Unity users know as internal-edge catching. The owner's ruling closes it at the
  root: **a square is its own primitive, not two triangles** — the collision representation
  keeps quads as quads, so no interior diagonal exists to catch on, and welding is only ever
  owed to a genuine triangle soup; contact normals come from faces, never from an edge between
  coplanar neighbours, and the collision geometry derives from the same source as the
  reflectors and the mesh, with adjacency. *Fixed order*, because the hull and the axis
  enumeration are part of the replayed state and must not depend on how a container happened
  to iterate. **A body slides along any face, with friction, and the slide makes a sound**:
  the contact persists across ticks as a sliding contact, the traction the physics already
  applies to the floor applies to every face, and a sliding contact authors an acoustic event —
  a *scratch*, its strength from slip speed against normal load, its position the contact
  point — delivered through the same acoustics the voice already uses, so creatures hear each
  other scrape along a wall (and themselves: in their bins, never as an arrival - § The scrape)
  and spectators hear it Doppler-shifted. What is reported is also
  what is sensed: a contact is a **point on the body, a world normal, a depth and a slip
  velocity**, which is the creature host's touch sense and travels in the `PROPRIOCEPTION`
  letter beside the specific force, to the owning host alone; the scratch
  is an `EVENT` kind beside the vocalisation. For a body of one segment the response stays
  kinematic — minimal-translation separation and velocity projection; a chain meets the floor and
  the risers inside its own solver (see [The undulation propels](#the-undulation-propels)).
- **Three named non-goals**, so nobody helpfully builds them: no node handoffs (single-process
  authority is the design, and the handoff seam is where UO's dupes lived), no time dilation
  (EVE's TiDi bends dt, and dt is sacred here), and no database-backed hot persistence (the
  snapshot-plus-action-log is stronger until the first world anyone regrets losing). A fourth,
  **no rigid-body constraint solver**, stood here until the worm's articulated body pulled its
  trigger (2026-08-28); stacking and restitution keep their own trigger in the deferred table.

## Trust, in writing

The threat model, stated so it cannot ossify into an assumption nobody remembers choosing.

**v1 runs on one machine, on localhost, among processes the owner installed.** Therefore: no TLS,
no accounts, no rate limiting beyond sanity caps, no sandboxing of the owner's own DLL. These are
deferrals with triggers, not gaps — the trigger for the whole security tier is *the first
connection that is not 127.0.0.1*.

**What is NOT deferred**, because it is correctness wearing a security coat, and because the
audit's named disasters bit precisely here:

- Length-validated, bounds-checked parsing of every message, both directions — the server
  survives a malformed host and the host survives a malformed server (the Source-invite RCE
  taught that the wire bites both ways).
- Server-side sanitise-and-clamp as the only path into the world; the validator itself gets
  adversarial tests (NaN, infinities, denormals, replayed ticks, out-of-range indices).
- Rez-model caps and index checks server-side — the one variable-size client input.
- Sender-owns-creature on every action; one action stream per creature per tick.
- Creature-authored strings (a future name, a log line) are escaped by default in every surface
  that renders them — the Screeps Steam-client RCE was creep names containing script, and its
  deeper lesson was the posture: this project answers reports, and this document is its stated
  threat model.

**The sense-integrity stance, verbatim, with its triggers.** The creature host receives the full
pose broadcast in order to ray-trace its creature's senses locally; a modified host can therefore
feed its DLL perfect information. This is accepted — the maphack class is structurally
unpreventable with a GPL client holding world state, and there is nobody to cheat on a private
Grid — until any of these fires: a ranked or prized event; a host operated outside the
maintainers' circle of trust; credible suspicion of a Program acting on information it could not
have perceived; a world economy where scouting confers advantage. When one fires, the ladder is
climbed cheapest-first: per-host interest filtering in the already-filterable broadcast
(Valorant's fog: the data never arrives); server-controlled staleness beside it (EVE's ESI ships
cache timers that bound how fresh any read can be — degrading sense freshness without building
full interest management, on the same seam); post-hoc statistical audit against the logged poses
and the deterministic sense spec (the chess.com model — the only anti-cheat fully compatible
with a GPL client); server-computed hearing (cheap long before vision ever could move), for
which the shipped blueprint is RoboCup's rcssserver — per-agent percepts computed server-side on
a fixed cadence, with distance-degraded noise as a cheap integrity technique of its own.
Attestation and client scanning are rejected permanently.

**Programs as artefacts.** A native DLL is a malware distribution format the moment it is shared —
the Minecraft fractureiser incident and the Cities: Skylines auto-updater sabotage are the
ecosystem's scars. Policy from the first shared Program: Programs publish as source; no auto-update
mechanisms in Programs, ever; where a binary is genuinely unavoidable, reproducible builds and
published checksums are the fallback, never trust. When the grand vision needs strangers' Programs
running on strangers' hosts, the second Program format is WebAssembly — with **two budgets, not
one**: fuel for deterministic instruction metering (Battlecode's property), and epoch
interruption for wall-clock defence, because a fuel-only design still hangs on a spin fuel
accounting has not yet caught up with. On exhaustion, Battlecode's answer beats killing: the
Program *pauses and resumes exactly there* next tick. And the sandbox sits **inside** a process
boundary rather than replacing one — the language-level sandboxes rotted on their own vendors'
word (isolated-vm's README disclaims safety, the Node `vm`/`vm2` CVE lineage, Microsoft's
retirement of CAS). Should a hosted Program tier ever run on the authoritative machine, Halite's
containment recipe applies with its most forgettable ingredient made explicit: CPU and memory
limits, **and the network blocked**. Foreign native DLLs never execute on the server or
auto-ship to other owners' machines — .NET Terrarium tried exactly that, and Microsoft's own
retirement of its sandbox is the closing argument. If Master Control ever meters anything, the
fair shape is Screeps' bucket: a banked budget with a burst cap, so a quiet Program earns the
right to think hard occasionally.

## Determinism and replay, scoped

The claims survive networking and come out sharper, provided they are stated precisely:

- **The world replays bit-identically** from (seed, initial state, action log) on the server's
  build — **per build, any machine**, since 2026-08-27. Only one process ever simulates and it
  never touches a GPU, and since the owner's ruling of that day the world owns its
  transcendentals (master-control's `src/trig.rs`: `sin`, `cos`, `atan2` built from IEEE basic
  arithmetic alone, the platform's libm banned from the crate), so the only floating-point
  between one state and the next is arithmetic every machine rounds identically. Cross-machine
  floating-point divergence, the ruin of lockstep RTS replays, was architecturally irrelevant
  here and is now impossible by construction; the chain golden life recorded on a Windows desk
  and re-simulated by Clu on a Linux runner, bit for bit, is the proof on every push. What is
  not promised: agreement across builds (another compiler, another `target-cpu`) — the log
  carries its build stamp and Clu names a different one. Perception keeps whatever libm it
  likes: a picture is not state.
- **Replay-correctness and rollback-correctness are two different properties, and this design
  needs the first.** Rollback needs only snapshots: save the state, restore the state, no
  demands on the operations in between. Replay needs deterministic operations: the same log
  through the same code must produce the same state, every bit, with no snapshot to fall back
  on. Conflating them is how a replayer quietly stops proving anything - a world that restores
  from snapshots can look replayable for months. The Disk is a recording, Clu re-simulates from
  the input log alone and compares hashes, and the state hash covers hidden state; that is the
  replay property, held by construction (`clippy.toml` bans the hidden-state sources, the random
  walk hashes twice) rather than by hope. (The distinction is the owner's, from
  another of the owner's projects.)
- **The Programs do not replay.** Actions were produced by Programs fed GPU-rendered senses on
  whatever hardware the host had; the same seed run live again yields a different history. The
  log reproduces the world *given* the actions; it does not reproduce the creatures' decisions.
  Written here so the stronger claim is never accidentally made.
- **Host-side acoustics is world physics computed by a client**, and that is a real deviation
  from "the server is the game", accepted deliberately: the acoustic model is normatively
  specified (ACOUSTICS.md and the header constants), version-pinned in the handshake, and hosts
  are conformant renderers of it. If conformance ever matters adversarially, hearing is the
  first sense that moves server-side.
- **The tick-overrun sentence**, written before it is needed: if a tick exceeds 31.25 ms of wall
  time, subsequent ticks run late; simulation time never stretches; the log is tick-indexed and
  unaffected. dt is sacred; the wall clock is the degree of freedom. That one sentence closes
  the spiral-of-death door.

### The undulation propels

The owner's third ruling (2026-08-28): *the worm still seems pushed by an invisible force
rather than propelled by its undulation - model it physically; realism is everything, not just
the bio side.* And the picture to build to: the worm is a robot, and the pivots where the
spikes touch are servo motors. Until then the head was the one rigid body the world stepped,
on the ground its command was its velocity, and the trail was kinematic with a wave laid over
it for the look; nothing pushed against anything.

- **Master Control's chain is articulated** (its Etape 8; movement 1 in #41). Every segment,
  the head included, is a rigid body; consecutive segments share a joint tip held by a
  constraint - the pivot - and a servo at every joint holds the angle between neighbours to a
  commanded target through a spring of a muscle's stiffness; each segment's spikes rub on the
  floor with Coulomb friction. The solver is XPBD - substeps and Gauss-Seidel sweeps in a fixed
  count and a fixed order, IEEE arithmetic and the world's own trig - so replay per build any
  machine holds, and the chain golden proves it on both platforms. The head still meets risers
  and the air with the hull code, and a head the world moved pulls its chain after it within
  the tick. Propulsion is friction's answer to the wave, not a command's: with isotropic
  friction (movement 1) the wave wriggles in place. Movement 2 is the keels, and the honest
  finding behind them: a sharp spike on a hard floor rubs the same in every direction and could
  propel nothing - what a spiky body rests on is its *tubes*, and a tube lying along the floor
  is a runner that glides along itself and ploughs across itself. Master Control reads each
  body's runners from its hull at rez rather than declaring them (the worm's are two, thirty
  degrees either side of its axis - a V-keel, the two bottom-face tubes of the pitched body),
  and friction is Coulomb's per runner, component by component, so its force leans away from
  the slide; that lean is the thrust. The same wave that wriggled in place carries the worm
  1.3 m in ten seconds, straight, and as far backwards in reverse - a fraction of the wave's
  own speed, reported as a finding: the owner's rule is that speed is not the target, realism
  is, and nothing is tuned for a number. From movement 3 the gait is the creature's, on the
  same terms.
- **The gait is the creature's.** Until the wire carries servo targets (movement 3: link v9,
  client ABI 9, `TglActions` turning from a speed and a turn into the angles a Program asks its
  joints to hold, the servo's torque declared by the body), the world bridges the old actions
  into a travelling wave of targets bounded so the wave's phase speed is the declared top speed.
  A bridge, documented as one; the Program - rc-worm's own wave generator, the panel's keys
  driving it - brings the gait itself, which is the bio side's to shape. Movement 4 gives every
  joint's angle back as proprioception; movement 5 lets every segment meet risers and the air
  for itself.
- **Movement 3: the gait is the creature's.** Link v9 carries it - `REZ` declares a body's
  servos by bound, `ACTIONS` the angle each is asked to hold - and the Program ABI (8) does the
  same: `TglCreatureDesc` states the Grid's limit for each actuator class and `TglActions`
  carries `joint_targets[7]`. Which actuators a body has follows from the body it brings - a
  chain is a row of servos at its pivots and has no velocity actuator, a body of one segment
  the reverse - and the Grid tells the world so at `REZ`, a bound of zero being no such
  actuator (the Program ABI's own rule; nothing is retired). Master Control's gait bridge is
  gone: every servo holds what it is asked, within its swing and with no more than its torque
  (XPBD's multiplier accumulated and clamped - past its torque a servo stalls). rc-worm brings
  the first gait: a travelling wave of joint angles, the panel's forward and turn being how
  hard the wave runs and which way the body bends. The Grid's host relays the targets with
  the tick-1 resend the message always had.
- **Movement 4: the joints back as proprioception.** Link v10's letter carries every servo's
  reading - `joint_angles[7]`, the neighbours' yaw difference brought within a turn, the joints
  the chain has and zero beyond - and the Program ABI (9) copies it into `TglSenses` beside the
  speeds. The encoder's reading, not the command: a servo still swinging, stalled past its
  torque or bent by the world reads differently from what it was asked, and that is the gait's
  readback. Reported by the world rather than subtracted on the Grid because the letter is the
  body's one channel of self-report and movement 5's servo load cannot be derived from poses.
- **Movement 5: every segment meets the world for itself.** Master Control's chain is solved
  in three dimensions - height and pitch under gravity, ball-joint pivots, every vertex of
  every segment's hull against its own floor and the risers, the squeeze against a wall
  inherent - and link v11 carries a pitch on every pose and every servo's torque in the letter.
  The Program ABI (10) copies the torque into `TglSenses` beside the angle; the Grid turns
  each instance by its pitch about its right hand after its yaw, and the spectator
  interpolates it with the rest. The Grid still derives nothing.
- **The Grid draws what it is sent** and needs nothing new: a pose per segment was already in
  every row. What changes on the Grid is what the eye sees - a body that goes where its own
  pushing takes it.

## Deferred, with triggers

| Deferred | Trigger to build it |
|---|---|
| UDP transport + reliability layer | Measured loss stuttering motion through TCP stalls, or human-piloted control over the internet |
| Delta compression, acked baselines | Per-tick state approaching a quarter of an MTU (~50× today's size). Refused rather than merely postponed: at ~500 bytes per tick the bookkeeping costs more than it saves |
| Interest management / area-of-interest | Sense-integrity triggers above, or fan-out beyond ~100 entities / ~16 clients |
| Client-side prediction, lag compensation | A human whose reflexes are in the loop across a network. rc-worm's panel puts one in the loop today, on one machine, with no latency to hide; whether the long arc's avatars ([VISION.md](VISION.md#the-long-arc)) bring this trigger is open |
| TLS, accounts, tokens, rate limiting | The first connection that is not 127.0.0.1 |
| Persistence (the world survives the server) | The first world anyone regrets losing; until then, snapshot + action log is stronger than a database |
| Spectator delay | Participants able to consume the spectator feed as a side channel |
| Audio beyond parametric pings, scratches and Doppler (HRTF, spectator-side occlusion) | The spectator's ears caring, which is a taste decision, not a measurement. Doppler itself left this row on 2026-08-21 — the owner ruled it realism owed now — and the parametric ears landed on 2026-08-22 |
| Rigid-body dynamics (constraint solver, stacking, friction cones, restitution) | **Triggered** (2026-08-28, the third ruling): the worm is an articulated body, and master-control's Etape 8 builds the solver movement by movement - see [The undulation propels](#the-undulation-propels). Stacking and restitution stay on their own triggers: objects resting on one another |
| WebAssembly Program tier, out-of-process DLL runner | The first community Program from outside the circle of trust |

## The four repositories

Where the four are going together is [VISION.md § The Long Arc](VISION.md#the-long-arc). Which
repository will hold its level editor is open, and so is where the human client grows beyond
rc-worm's panel; the table below gives neither to anyone.

| Repository | Eventually owns | Today |
|---|---|---|
| **master-control** | The world: authoritative tick, roster-of-record, validation, broadcast, the logs. Deviceless forever | Built: the heartbeat, the roster of record, the validator and its adversarial suite, the physics (hulls, exact contacts, friction, scratches, and the articulated chain: XPBD, a servo at every joint, every segment meeting the floor and the risers in three dimensions), the Disk with rollover, the input log, and Clu |
| **link** | Link — the wire of the Grid: the protocol library Master Control and every TronGrid Lite instance load as the same shared binary; Rust behind a plain C ABI, `std` only, zero third-party crates | Protocol v12, twelve messages, every one flowing its own way only; the Disk recorder and replayer |
| **tron-grid-lite** | The client in today's two roles, the senses, the renderer, the shared world definition the server fingerprints | The Grid as perceived: `--window` watches and listens, `--program` hosts a creature, `--replay` plays a Disk; the physics left for Master Control |
| **rc-worm** | The first Program: the DLL, its Qt panel (which the long arc counts as v0 of the human client, [VISION.md](VISION.md#the-long-arc)), eventually the Blender body | Living: the DLL, at Program ABI 12, rezzes an eight-segment worm that brings its own gait - a travelling wave of servo targets - and a User at its Qt panel sees what the worm senses and steers how hard the wave runs and which way it bends |

The protocol went to its own repository for three reasons with names. The parser is the attack
surface — the Dark Souls III remote-code execution and the CS:GO pre-auth overflows were
memory-safety bugs in C++ packet parsers, which is why the one component that eats hostile bytes
is the organisation's one memory-safe-language component. One implementation loaded by both ends
cannot drift — the duplicated-fact doctrine applied at repository scale, the same reasoning
`static_assert` applies at header scale. And a contract between two parties should live with
neither party — the Program ABI already established that shape inside this repository, and the
wire is the same kind of thing between repositories.

The audit's codebase brief (research-archive brief 11) maps the split seam by seam: `stepBody` is
already a free function of a creature and the ground; `beginTick` is already the settled-roster
boundary the network slides into; the world-definition constants had to leave `main.cpp`'s
anonymous namespace for any second consumer to exist — they now live in
`src/world_definition.hpp` — and `src/` carries the `grid` library target its own test files once
worked around.

**The `grid` library is two worlds fused, and they part ways** (the owner's ruling, 2026-08-21,
following Master Control's move to Rust). The **perceived world** — geometry, materials,
reflectors, the stage, the senses, the world client and the live view's stage — stays here
forever: its consumers are the spectator and the creature host, rendering and sensing, C++ with
a GPU, and the server never renders. The **simulated world** — `stepBody`, `sanitiseAndClamp`
and the intent they act on — followed its owner out at Master Control's Etape 2, **executed**:
the port lives in `master-control` as the one implementation and the flagship's copies are
deleted. The roster calls the Program, replaces non-finite requests with zero and bounds each
actuator before staging the intent. Master Control independently validates every intent and
applies its own limits before stepping the body. "The server is the man" is a runtime
doctrine, but source gravity following it keeps the authoritative code in the memory-safe
language, under the build that pins the floating-point environment. The consequences arrived as
accepted: the local `--program --ticks` mode retired outright — and returned as the wire host
(`--program` now dials Master Control, rezzes the Program's body and ticks the Program on the
world's telling, 2026-08-22) — and the per-tick hash guards the real thing in the server's
suite. The ground function resolved its two-consumer life as a **contract function**: the C++
copy stays (the floor mesh is generated from it), the Rust port steps physics against it, and
golden vectors generated by the C++ side hold the pair together bit-exactly — the mirror
pattern link's own protocol twin established, with `WELCOME`'s world-definition fingerprint
joining at the REZ bump. The step port is held by a golden trajectory with tolerances, because
no two libms agree in the last bit of an arc's sin and cos. Considered and rejected: the world definition moving into the link repository on the
lives-with-neither pattern — world geometry is not a wire contract, and link's whole identity is
the minimal zero-crate component that eats hostile bytes.

**Two more placement rulings from the same review.** The flagship's `rehearsal_master_control`
tool was a second implementation of Master Control's part, licensed only by the real one's
absence — and it retired the day the heartbeat landed in `master-control`, exactly as ruled;
the in-test `RehearsalMasterControl` class stays, being a test double for the client. And the Program ABI
(`libs/program-abi`) is, by this document's own lives-with-neither reasoning, eventually
misplaced: its two parties are the Grid and the Programs, and the Programs live in other
repositories. It extracts into its own contract repository when `rc-worm` unpauses — the trigger
is the second party becoming real, and not before, because an extraction with one consumer is
ceremony. A note beside that ruling (2026-10-10): `rc-worm` has since unpaused and builds
against Program ABI 11, so the trigger has fired; the extraction has not been made yet, and
until it is the header stays the flagship's to move and `rc-worm` vendors it.

## The four decisions, taken

The owner delegated these four calls to the implementation (2026-08-11) with one standing
instruction — follow the grand vision — and the grand vision is what each answer serves: a
persistent world of AI creatures that strangers' machines eventually join, watched by humans who
only ever visit.

1. **Authority model: confirmed as written.** Master Control owns physics and truth; clients own
   perception. A world many hosts share has exactly one way to stay one world, and every surveyed
   alternative is a named disaster above.
2. **Transport: TCP first**, with the UDP triggers as written. The vision needs the protocol's
   *semantics* to be datagram-shaped — tick-stamped, latest-wins, self-contained — and they are;
   the socket underneath is swappable the day a measurement demands it.
3. **World roster: dynamic from day one.** Hosts join and leave a running world; a join is a
   `REZ` broadcast and a stage rebuild, a leave is a `DEREZ`, and late arrival is not a special
   case because the protocol never made it one. This is the call the vision decides outright: a
   world that must be restarted to admit a newcomer is a session, and the Grid is not a session.
4. **The defer list: blessed as written.** Every deferral above keeps its trigger, and the
   triggers are the vision's own milestones — the first foreign connection, the first stranger's
   host, the first competitive stake — so deferring now and building at the trigger *is* the
   convergence path, not a detour from it.

A note beside that record (2026-10-10): the grand vision is now public in full, as
[VISION.md § The Long Arc](VISION.md#the-long-arc), and in it humans do more than visit - human
Users are to enter the world with avatars and meet its creatures. The four answers stand as taken,
and the defer list keeps its triggers; whether the long arc's avatars bring the prediction trigger
is open (see [Deferred, with triggers](#deferred-with-triggers)).

## The long-term invitation

The owner's standing goal for the organisation (2026-08-22): once the Grid can host a stranger's
creature — the creature-host wire mode, the roster of record, a spectator that draws real bodies
— **reach out to the OpenWorm community, and to the other groups simulating AI animals, and
invite their creatures to live in the Grid.** The whole topology is built so that a Program
written elsewhere needs only the Program ABI and a host process: Master Control owns the world,
the wire is one shared binary, the sense spec is fixed per species, and a host that crashes
leaves its creature embodied. Those are the properties a visiting lab needs before it lends a
creature to a world it does not run. The invitation is the milestone that makes them real
rather than argued; the trust tier's triggers (the first connection that is not `127.0.0.1`, the
first stranger's host) are the work the invitation will pull in. OpenWorm is credited in
`docs/RELATED_WORK.md`; they are the first to ask, because the worm is the first creature.

## The operations console, ruled ahead of time

The owner's direction (2026-08-22): Master Control will eventually be **a service — the Rust
heartbeat as the backend, serving its own single-page management dashboard, in Svelte, over
HTTP.** This is the shape every shipped world converges on: the game protocol is one thing, and
beside it sits an operations plane — who is connected, what the world holds, tick pacing and
overruns, the logs and the hash, kick and derez, pause and snapshot — on ordinary web
technology, for the humans who *run* the world rather than the creatures who live in it. The
owner ruled it **in-process**: one binary to run, one port to remember beside Tron's. Three
conditions make that honest. **Its own thread, and a mailbox.** The heartbeat publishes a
read-only snapshot of the world per tick; the HTTP thread serves from that and never touches
the simulation, and an operator's action is a message the heartbeat drains at its own quota
like any citizen's — a browser tab can stall nothing. **`std`-only stays.** A minimal HTTP/1.1
and WebSocket server is a few hundred lines of the hand-rolled-parser discipline Link already
lives by, validated the way the wire is; the Svelte bundle is built in its own directory of the
repository and embedded at build time, because static bytes need no crates. **Localhost-bound
until the trust tier.** The one real argument for a separate process is that a browser-facing
parser then sits inside the authoritative process; at trust v1 that is accepted, and the first
connection that is not `127.0.0.1` is the trigger to put TLS and authentication in front of it
— a reverse proxy, or the split — rather than to grow them inside. Trigger to build it: the
first time a human needs to operate the world without reading its logs.
