/*
    Copyright (C) 2026 The AiQuokkaWannabe Authors https://github.com/ai-quokka-wannabe/tron-grid-lite

    This program is free software: you can redistribute it and/or modify it under the terms of
    the GNU General Public License as published by the Free Software Foundation, either version
    3 of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
    without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
    See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along with this program.
    If not, see https://www.gnu.org/licenses/.
*/

#pragma once

#include "link_library.hpp"
#include <math/vector.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

/*!
    The client's living copy of Master Control's world: what TICK_STATE said, remembered one
    telling deep so the picture can interpolate between the two newest ticks rather than jump,
    with no prediction ever. One telling is the depth localhost TCP actually needs — delivery
    jitter here is microseconds against a 31 ms tick — and the blueprint's two-to-three-tick
    ring buffer (TOPOLOGY.md § The spectator) deepens this exact seam the day the UDP trigger
    fires. Clients own perception; the world stays the server's.
*/
namespace WorldClientLib
{

    /*!
        Master Control's BYE: the world ending on request - the tick in hand finished, the log
        closed - which a client meets as the end of its run, not as a failure. Its own type so
        `main` can tell the two apart: every other exception out of the wire is an error.
    */
    class WorldEnded : public std::runtime_error {
    public:
        WorldEnded() :
            std::runtime_error{"Master Control ended the world (BYE)."}
        {
        }
    };

    /*!
        A creature's body as REZ told it: the bounds and the render model the host offered and
        Master Control relayed, verbatim. Kept by creature so the stage can build the real shape
        the first telling stands it in; empty rows are a bodiless creature, which wears the
        placeholder.
    */
    struct Body {
        LnkRez rez{};
        std::vector<LnkRezVertex> vertices;
        std::vector<LnkRezTriangle> triangles;
        std::vector<LnkRezMaterial> materials;

        [[nodiscard]] bool empty() const noexcept
        {
            return triangles.empty();
        }
    };

    //! A sound with the velocity its source had when the world sounded it.
    struct SoundEvent {
        LnkEvent m_event{};
        MathLib::Vec3 m_source_velocity{};
    };

    //! One creature as the world last told it, with the previous telling kept for interpolation.
    struct CreatureTrack {
        LnkCreatureState newest{};
        LnkCreatureState previous{};
    };

    //! A creature's pose a fraction of the way from the previous telling to the newest.
    struct InterpolatedCreature {
        std::uint32_t creature_id{0u};
        float position[3]{};
        float yaw{0.0f};
        //! Radians about the body's right hand, positive nose up, blended like the yaw.
        float pitch{0.0f};
        float vocalisation{0.0f};
        //! The chain: segments, the head counted, and the trailing segments' poses blended the
        //! same way, `segment_count - 1` of them meaningful.
        std::uint32_t segment_count{1u};
        LnkSegmentPose segments[LNK_SEGMENTS_MAX - 1u]{};
    };

    /*!
        The world this Grid is built from, in Link's words: the floor (`GRID_FLOOR_CONFIG`), the
        tick (`RosterLib::TICK_SECONDS`) and the body's half height — the fields Master Control
        must agree on before a creature's position means the same thing at both ends. One
        function, so the client and the tests describe the same world; the fingerprint over it
        is the loaded library's to compute, never this side's.
    */
    [[nodiscard]] LnkWorldDefinition worldDefinition() noexcept;

    //! A Link status in words, for the refusals this side throws.
    [[nodiscard]] std::string statusName(LnkStatus status);

    class Client {
    public:
        /*!
            Loads Link from beside the executable — the residence rule — and walks the whole
            handshake to the given `host:port` as a spectator. Throws std::runtime_error with
            the ruled refusal on failure: a server that refused quotes its words verbatim, and
            an absent one earns "no Master Control at the address — is it running?". There is
            deliberately no silent fallback: a fallen server must never look like an empty
            world.
        */
        Client(const std::string& address, std::chrono::milliseconds handshake_timeout);

        /*!
            Clu's half: opens a Disk instead of dialling a world. The same client, the same
            poll, the same picture - a replay viewer is a spectator whose socket is a file. The
            Disk's header is judged as a handshake is (another contract, another world: refused
            in words), and its frames are paced by the recorded dt against the wall clock, so a
            Disk plays back at the speed the world ran: a tick is applied only when its time has
            come. At the end of the Disk the world stands still rather than ending - see `ended`.
        */
        explicit Client(const std::filesystem::path& disk);

        //! Says BYE and closes. A courtesy, not a contract: a power cut sends no BYE either.
        ~Client();

        Client(const Client&) = delete;
        Client& operator=(const Client&) = delete;
        Client(Client&&) = delete;
        Client& operator=(Client&&) = delete;

        /*!
            Drains everything the socket holds whole: TICK_STATE replaces the world (the
            broadcast is a full snapshot, so a creature absent from it is gone), EVENT queues
            for the ears, DEREZ removes. Never blocks. Throws when the world is over — BYE, a
            closed connection, or a frame the contract refuses — because a spectator with no
            world has nothing left to watch. Replay uses one clock reading for the whole poll.
            Returns true only if a fresh snapshot started a new blend.
        */
        bool poll(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());

        //! Fraction of a tick since the last accepted snapshot. A departure alone cannot restart it.
        [[nodiscard]] float blendFraction(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) const noexcept;

        [[nodiscard]] const LnkWelcome& welcome() const noexcept
        {
            return m_welcome;
        }

        //! True once a replayed Disk has been played to its end: the last telling stands.
        [[nodiscard]] bool ended() const noexcept
        {
            return m_ended;
        }

        //! True when this client replays a Disk rather than watching a live world.
        [[nodiscard]] bool replaying() const noexcept
        {
            return m_replay.has_value();
        }

        //! The newest tick named by WELCOME, an accepted snapshot or a departure.
        [[nodiscard]] std::uint64_t tick() const noexcept
        {
            return m_tick;
        }

        [[nodiscard]] std::size_t creatureCount() const noexcept
        {
            return m_creatures.size();
        }

        /*!
            Every creature's pose, `alpha` of the way from the previous telling to the newest —
            0 draws the world one tick late, 1 draws it as freshly as it is known. Yaw takes the
            shortest arc, so a creature crossing the ±pi seam turns a few degrees rather than
            almost a full circle.
        */
        [[nodiscard]] std::vector<InterpolatedCreature> interpolated(float alpha) const;

        //! Sounds accepted since the last drain, oldest first. An event must match the current
        //! tick and its accepted snapshot. A departed creature keeps its velocity for that
        //! snapshot only. A sound from an orb has zero velocity.
        [[nodiscard]] std::vector<SoundEvent> drainEvents();

        //! The newest row for a creature, or null for one the world does not hold.
        [[nodiscard]] const LnkCreatureState* newest(std::uint32_t creature_id) const noexcept
        {
            const auto known{m_creatures.find(creature_id)};
            return (known != m_creatures.end()) ? &known->second.newest : nullptr;
        }

        /*!
            The orbs of food the newest telling held, in the world's order: where each stands,
            how big, how much is left. Replaced whole by every telling, as the creatures are, so
            an orb eaten to nothing is simply absent from the next one. Not interpolated: an orb
            does not move, and its quantity is the world's to step.
        */
        [[nodiscard]] const std::vector<LnkFoodState>& foods() const noexcept
        {
            return m_foods;
        }

        //! Every body REZ has told and DEREZ has not yet taken, by creature.
        [[nodiscard]] const std::unordered_map<std::uint32_t, Body>& bodies() const noexcept
        {
            return m_bodies;
        }

        //! Bumped whenever the set of shapes changes - a REZ with rows, or a DEREZ of one - so a
        //! stage can tell a world whose geometry moved from one whose placements did.
        [[nodiscard]] std::uint64_t bodiesGeneration() const noexcept
        {
            return m_bodies_generation;
        }

    private:
        LinkLib::Library m_library;
        LnkClient* m_connection{nullptr};
        LnkWelcome m_welcome{};
        std::uint64_t m_tick{0u};
        //! WELCOME and DEREZ can name a tick before the first snapshot for it arrives.
        std::optional<std::uint64_t> m_last_telling;
        std::chrono::steady_clock::time_point m_telling_arrived{};
        std::unordered_map<std::uint32_t, MathLib::Vec3> m_departed_velocities;
        std::unordered_map<std::uint32_t, CreatureTrack> m_creatures;
        std::vector<LnkFoodState> m_foods;
        std::vector<SoundEvent> m_events;
        std::unordered_map<std::uint32_t, Body> m_bodies;
        std::uint64_t m_bodies_generation{0u};

        //! Pace the Disk from the first accepted snapshot. A pending view borrows its rows
        //! until the next Link poll, which waits until the view has been applied.
        struct Replay {
            std::chrono::steady_clock::time_point m_began{};
            std::optional<std::uint64_t> m_first_tick;
            std::optional<LnkMessageView> m_pending;
        };
        std::optional<Replay> m_replay;
        bool m_ended{false};

        void drainMessages(std::chrono::steady_clock::time_point now);

        //! One message applied to the picture; shared by the live and the replayed paths.
        void apply(const LnkMessageView& view);
        void applyTelling(const LnkTickStateHeader& header, const LnkCreatureState* rows, const LnkFoodState* foods);
    };

}
