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

#include "world_client.hpp"

#include "roster.hpp"
#include "world_definition.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace
{

    //! A Disk from an older writer can lack a usable clock. Pace and blend by the same step.
    [[nodiscard]] float tickSeconds(const LnkWelcome& welcome)
    {
        const float seconds{welcome.nominal_dt_seconds};
        return (std::isfinite(seconds) && (seconds > 0.0f)) ? seconds : RosterLib::TICK_SECONDS;
    }

    //! The two poses' straight blend, except yaw, which takes the shortest arc across ±pi.
    [[nodiscard]] WorldClientLib::InterpolatedCreature blend(const WorldClientLib::CreatureTrack& track, const float alpha)
    {
        constexpr float TWO_PI{6.2831853071795864769f};

        WorldClientLib::InterpolatedCreature result{};
        result.creature_id = track.newest.creature_id;
        for (std::size_t axis = 0u; axis < 3u; ++axis) {
            result.position[axis] = track.previous.position[axis] + (track.newest.position[axis] - track.previous.position[axis]) * alpha;
        }
        const float turn{std::remainder(track.newest.yaw - track.previous.yaw, TWO_PI)};
        result.yaw = track.previous.yaw + turn * alpha;
        result.pitch = track.previous.pitch + (track.newest.pitch - track.previous.pitch) * alpha;
        result.vocalisation = track.previous.vocalisation + (track.newest.vocalisation - track.previous.vocalisation) * alpha;
        // The chain blends segment by segment the way the head does. A chain that just changed
        // length (a re-rez) blends against itself: the newest telling's own poses stand.
        result.segment_count = std::max(1u, track.newest.segment_count);
        const bool same_chain{track.previous.segment_count == track.newest.segment_count};
        for (std::uint32_t segment{0u}; segment + 1u < result.segment_count; ++segment) {
            const LnkSegmentPose& now{track.newest.segments[segment]};
            const LnkSegmentPose& before{same_chain ? track.previous.segments[segment] : now};
            for (std::size_t axis = 0u; axis < 3u; ++axis) {
                result.segments[segment].position[axis] = before.position[axis] + (now.position[axis] - before.position[axis]) * alpha;
            }
            const float segment_turn{std::remainder(now.yaw - before.yaw, TWO_PI)};
            result.segments[segment].yaw = before.yaw + segment_turn * alpha;
            result.segments[segment].pitch = before.pitch + (now.pitch - before.pitch) * alpha;
        }
        return result;
    }

}

namespace WorldClientLib
{

    std::string statusName(const LnkStatus status)
    {
        switch (status) {
        case LNK_REFUSED:
            return "refused";
        case LNK_HANDSHAKE_TIMED_OUT:
            return "the handshake timed out";
        case LNK_PEER_CLOSED:
            return "the connection closed";
        case LNK_FRAME_REFUSED:
            return "a frame the contract refuses";
        case LNK_GARBLED:
            return "a garbled handshake";
        case LNK_IO:
            return "an i/o error";
        case LNK_BAD_ARGUMENT:
            return "a bad argument";
        case LNK_PANIC:
            return "a fault inside Link";
        default:
            return "status " + std::to_string(status);
        }
    }

    LnkWorldDefinition worldDefinition() noexcept
    {
        return LnkWorldDefinition{
            .floor_cells = GRID_FLOOR_CONFIG.cells,
            .floor_cell_size = GRID_FLOOR_CONFIG.cell_size,
            .floor_height = GRID_FLOOR_CONFIG.height,
            .relief_amplitude = GRID_FLOOR_CONFIG.relief_amplitude,
            .relief_wavelength = GRID_FLOOR_CONFIG.relief_wavelength,
            .relief_octaves = GRID_FLOOR_CONFIG.relief_octaves,
            .relief_terraces = GRID_FLOOR_CONFIG.relief_terraces,
            .relief_seed = GRID_FLOOR_CONFIG.relief_seed,
            .dt_seconds = RosterLib::TICK_SECONDS,
            .body_half_height = RosterLib::BODY_HALF_HEIGHT,
        };
    }

    Client::Client(const std::string& address, const std::chrono::milliseconds handshake_timeout) :
        m_library(LinkLib::Library::besideExecutable())
    {
        LnkStatus status{LNK_PANIC};
        std::array<char, 256> detail{};

        // The world goes into the handshake: a Master Control built from a different floor or
        // tick refuses this Grid at the door, and this Grid refuses such a Master Control's
        // WELCOME - the skew bites both ways, in words naming both fingerprints.
        const LnkWorldDefinition definition{worldDefinition()};
        const std::uint64_t world_fingerprint{m_library.vtable().world_fingerprint(&definition)};

        m_connection = m_library.vtable().connect(address.c_str(), LNK_ROLE_SPECTATOR, world_fingerprint, static_cast<std::uint32_t>(handshake_timeout.count()),
            &m_welcome, &status, detail.data(), static_cast<std::uint32_t>(detail.size()));

        if (m_connection == nullptr) {
            const std::string words{detail.data()};
            if (status == LNK_REFUSED) {
                throw std::runtime_error{"Master Control at " + address + " refused this Grid: " + (words.empty() ? statusName(status) : words)};
            }
            throw std::runtime_error{"No Master Control at " + address + " - is it running? (" + (words.empty() ? statusName(status) : words) + ")"};
        }

        m_tick = m_welcome.current_tick;
    }

    Client::Client(const std::filesystem::path& disk) :
        m_library(LinkLib::Library::besideExecutable())
    {
        LnkStatus status{LNK_PANIC};
        std::array<char, 256> detail{};

        const LnkWorldDefinition definition{worldDefinition()};
        const std::uint64_t world_fingerprint{m_library.vtable().world_fingerprint(&definition)};
        const std::string path{disk.string()};

        m_connection = m_library.vtable().replay_open(path.c_str(), world_fingerprint, &m_welcome, &status, detail.data(), static_cast<std::uint32_t>(detail.size()));
        if (m_connection == nullptr) {
            const std::string words{detail.data()};
            if (status == LNK_REFUSED) {
                throw std::runtime_error{"The Disk at " + path + " refused this Grid: " + (words.empty() ? statusName(status) : words)};
            }
            throw std::runtime_error{"No Disk at " + path + " (" + (words.empty() ? statusName(status) : words) + ")"};
        }

        m_tick = m_welcome.current_tick;
        m_replay.emplace();
    }

    Client::~Client()
    {
        if (m_connection != nullptr) {
            m_library.vtable().close(m_connection);
        }
    }

    bool Client::poll(const std::chrono::steady_clock::time_point now)
    {
        const std::optional<std::uint64_t> before{m_last_telling};
        drainMessages(now);
        if (m_last_telling == before) {
            return false;
        }
        m_telling_arrived = now;
        return true;
    }

    float Client::blendFraction(const std::chrono::steady_clock::time_point now) const noexcept
    {
        if (!m_last_telling.has_value()) {
            return 1.0f;
        }
        const float elapsed{std::chrono::duration<float>{now - m_telling_arrived}.count()};
        return std::clamp(elapsed / tickSeconds(m_welcome), 0.0f, 1.0f);
    }

    void Client::drainMessages(const std::chrono::steady_clock::time_point now)
    {
        if (m_ended) {
            return;
        }
        LnkMessageView view{};

        for (;;) {
            /*
                A snapshot or departure read ahead of its time waits here. Apply it before
                asking Link for another message, preserving both the order of the Disk and
                the lifetime of the borrowed rows.
            */
            if (m_replay.has_value() && m_replay->m_pending.has_value()) {
                // Compare elapsed seconds, so a Disk beginning near the last possible tick
                // can never wrap the replay clock. Subtract the tick numbers before converting.
                const double dt{tickSeconds(m_welcome)};
                const double elapsed{std::chrono::duration<double>{now - m_replay->m_began}.count()};
                const LnkMessageView& pending{*m_replay->m_pending};
                const std::uint64_t tick{pending.type == LNK_MSG_DEREZ ? pending.as.derez.tick : pending.as.tick_state.header.tick};
                const std::uint64_t first{*m_replay->m_first_tick};
                if ((tick > first) && ((static_cast<double>(tick - first) * dt) > elapsed)) {
                    return;
                }
                apply(pending);
                m_replay->m_pending.reset();
            }

            const LnkStatus status{m_library.vtable().poll(m_connection, &view)};

            if (status == LNK_NOTHING_YET) {
                return;
            }
            if (status == LNK_PEER_CLOSED) {
                if (m_replay.has_value()) {
                    m_ended = true; // The Disk is played out: the last telling stands.
                    return;
                }
                throw std::runtime_error{"Master Control is gone: the connection closed."};
            }
            if (status != LNK_OK) {
                throw std::runtime_error{"The wire refused: " + statusName(status) + "."};
            }

            if (m_replay.has_value()) {
                if (view.type == LNK_MSG_BYE) {
                    m_ended = true;
                    return;
                }
                if (view.type == LNK_MSG_TICK_STATE) {
                    const std::uint64_t tick{view.as.tick_state.header.tick};
                    if ((tick < m_tick) || (m_last_telling == tick)) {
                        continue;
                    }
                    if (!m_replay->m_first_tick.has_value()) {
                        m_replay->m_first_tick = tick;
                        m_replay->m_began = now;
                    }
                    m_replay->m_pending = view;
                    continue;
                }
                if ((view.type == LNK_MSG_DEREZ) && m_replay->m_first_tick.has_value()) {
                    m_replay->m_pending = view;
                    continue;
                }
            }

            apply(view);
        }
    }

    void Client::apply(const LnkMessageView& view)
    {
        std::uint8_t pong_flush_remainder{0u};
        switch (view.type) {
        case LNK_MSG_TICK_STATE:
            applyTelling(view.as.tick_state.header, view.as.tick_state.states, view.as.tick_state.foods);
            break;
        case LNK_MSG_EVENT: {
            const LnkEvent& event{view.as.event};
            if ((m_tick != event.tick) || (m_last_telling != event.tick)) {
                break;
            }
            // An orb is still, even if its eater was moving. A call or scratch needs
            // the source's actual velocity in this snapshot, including after a DEREZ.
            MathLib::Vec3 velocity{};
            if (event.kind != LNK_EVENT_FOOD_GONE) {
                if (const LnkCreatureState* const source{newest(event.creature_id)}; source != nullptr) {
                    velocity = MathLib::Vec3{source->velocity[0], source->velocity[1], source->velocity[2]};
                } else {
                    const std::unordered_map<std::uint32_t, MathLib::Vec3>::const_iterator departed{m_departed_velocities.find(event.creature_id)};
                    if (departed == m_departed_velocities.end()) {
                        break;
                    }
                    velocity = departed->second;
                }
            }
            m_events.push_back(SoundEvent{.m_event = event, .m_source_velocity = velocity});
            break;
        }
        case LNK_MSG_DEREZ:
            if (view.as.derez.tick < m_tick) {
                break;
            }
            if (m_last_telling == view.as.derez.tick) {
                if (const LnkCreatureState* const source{newest(view.as.derez.creature_id)}; source != nullptr) {
                    m_departed_velocities[source->creature_id] = MathLib::Vec3{source->velocity[0], source->velocity[1], source->velocity[2]};
                }
            }
            m_creatures.erase(view.as.derez.creature_id);
            if (const auto body{m_bodies.find(view.as.derez.creature_id)}; body != m_bodies.end()) {
                if (!body->second.empty()) {
                    ++m_bodies_generation;
                }
                m_bodies.erase(body);
            }
            m_tick = std::max(m_tick, view.as.derez.tick);
            break;
        case LNK_MSG_PING:
            /*
                The keepalive contract's client half: a spectator is legitimately mute - it
                never sends ACTIONS - so answering PONG is the one proof of life it owes,
                and a server that hears nothing for LNK_KEEPALIVE_DEAD_MILLIS rightly reaps
                it. Found the honest way: the first real Master Control reaped this very
                client in its own integration test.
            */
            m_library.vtable().send_pong(m_connection, view.as.ping.nonce);
            m_library.vtable().flush(m_connection, &pong_flush_remainder);
            break;
        case LNK_MSG_REZ: {
            // A body's geometry, relayed for every citizen, validated whole by the wire:
            // kept by creature for the stage. A re-rez replaces; a bodiless one is kept too,
            // so the late joiner and the first citizen hold the same record.
            const LnkRezView& told{view.as.rez};
            Body body{};
            body.rez = told.rez;
            body.vertices.assign(told.vertices, told.vertices + told.rez.vertex_count);
            body.triangles.assign(told.triangles, told.triangles + told.rez.triangle_count);
            body.materials.assign(told.materials, told.materials + told.rez.material_count);
            const auto previous{m_bodies.find(told.rez.creature_id)};
            const bool shape_changes{!body.empty() || ((previous != m_bodies.end()) && !previous->second.empty())};
            m_bodies[told.rez.creature_id] = std::move(body);
            if (shape_changes) {
                ++m_bodies_generation;
            }
            break;
        }
        case LNK_MSG_BYE:
            throw WorldEnded{};
        case LNK_MSG_REFUSED:
            // A refusal is the world's letter to the host it refused; a spectator never rezzes,
            // and a replay reads whatever the Disk recorded, letters included. Named here so
            // the ignoring is deliberate, not a default.
            break;
        default:
            // A message a spectator has no use for - a stray PONG, a WELCOME repeated.
            // Ignored rather than fatal: it is well-formed, merely uninteresting.
            break;
        }
    }

    void Client::applyTelling(const LnkTickStateHeader& header, const LnkCreatureState* const rows, const LnkFoodState* const foods)
    {
        /*
            The broadcast is a full snapshot: everything alive is in it, so a creature it does
            not mention is gone, exactly as if a DEREZ had said so. Snapshot-authoritative
            removal keeps a lost DEREZ from leaving a ghost.
        */
        if ((header.tick < m_tick) || (m_last_telling == header.tick)) {
            return;
        }
        m_last_telling = header.tick;
        m_departed_velocities.clear();
        std::unordered_map<std::uint32_t, CreatureTrack> next;
        next.reserve(header.creature_count);
        for (std::uint32_t row = 0u; row < header.creature_count; ++row) {
            const LnkCreatureState& state{rows[row]};
            const auto known{m_creatures.find(state.creature_id)};
            CreatureTrack track{};
            track.newest = state;
            track.previous = (known != m_creatures.end()) ? known->second.newest : state;
            next.emplace(state.creature_id, track);
        }
        m_creatures = std::move(next);

        // The orbs likewise: the telling's whole larder, copied out of the library's borrow.
        m_foods.clear();
        if ((foods != nullptr) && (header.food_count > 0u)) {
            m_foods.assign(foods, foods + header.food_count);
        }
        m_tick = header.tick;
    }

    std::vector<InterpolatedCreature> Client::interpolated(const float alpha) const
    {
        const float clamped{std::clamp(alpha, 0.0f, 1.0f)};

        std::vector<InterpolatedCreature> result;
        result.reserve(m_creatures.size());
        for (const auto& [creature_id, track] : m_creatures) {
            static_cast<void>(creature_id);
            result.push_back(blend(track, clamped));
        }
        return result;
    }

    std::vector<SoundEvent> Client::drainEvents()
    {
        return std::exchange(m_events, {});
    }

}
