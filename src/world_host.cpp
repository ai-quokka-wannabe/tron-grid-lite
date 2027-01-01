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

#include "world_host.hpp"
#include "program_library.hpp"
#include "world_client.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

// The ABI's caps and the wire's are one number each, held together here, where the Grid speaks both.
static_assert(TGL_SEGMENTS_MAX == LNK_SEGMENTS_MAX, "TGL_SEGMENTS_MAX and LNK_SEGMENTS_MAX drifted apart");
static_assert(TGL_AMPHIDS == LNK_AMPHIDS, "TGL_AMPHIDS and LNK_AMPHIDS drifted apart");
static_assert(TGL_ODOUR_RECEPTORS == LNK_ODOUR_RECEPTORS, "TGL_ODOUR_RECEPTORS and LNK_ODOUR_RECEPTORS drifted apart");

namespace WorldHostLib
{

    void ProgramChoice::select(const std::string_view option, const std::string& identifier)
    {
        if (!m_identifier.empty()) {
            throw std::runtime_error{"Choose one Program with either --program or --watch."};
        }
        if (!ProgramLib::identifierIsWellFormed(identifier)) {
            throw std::runtime_error{std::string{option} + " needs a valid Program name."};
        }
        m_identifier = identifier;
        m_mode = (option == "--watch") ? Mode::Watch : Mode::Act;
    }

    Host ProgramChoice::connect(const std::string& address, const std::chrono::milliseconds timeout, RosterLib::Roster& roster) const
    {
        return Host{address, timeout, roster, m_mode};
    }

    Host::Host(const std::string& address, const std::chrono::milliseconds handshake_timeout, RosterLib::Roster& roster, const Mode mode) :
        m_library(LinkLib::Library::besideExecutable()),
        m_roster(roster),
        m_mode(mode)
    {
        LnkStatus status{LNK_PANIC};
        std::array<char, 256> detail{};

        // The same world as the spectator's, fingerprinted by the loaded Link: a Master Control
        // built from a different floor or tick refuses this host at the door, in words.
        const LnkWorldDefinition definition{WorldClientLib::worldDefinition()};
        const std::uint64_t world_fingerprint{m_library.vtable().world_fingerprint(&definition)};

        m_connection = m_library.vtable().connect(address.c_str(), LNK_ROLE_CREATURE_HOST, world_fingerprint, static_cast<std::uint32_t>(handshake_timeout.count()),
            &m_welcome, &status, detail.data(), static_cast<std::uint32_t>(detail.size()));

        if (m_connection == nullptr) {
            const std::string words{detail.data()};
            if (status == LNK_REFUSED) {
                throw std::runtime_error{"Master Control at " + address + " refused this host: " + (words.empty() ? WorldClientLib::statusName(status) : words)};
            }
            throw std::runtime_error{"No Master Control at " + address + " - is it running? (" + (words.empty() ? WorldClientLib::statusName(status) : words) + ")"};
        }

        m_told_tick = m_welcome.current_tick;
        m_telling_tick = m_welcome.current_tick;
        try {
            m_sent.resize(m_roster.creatures().size());
            m_previous.resize(m_roster.creatures().size());
            m_progress.assign(m_roster.creatures().size(), Progress::Missing);
            rezAll();
        } catch (...) {
            // The handshake succeeded, so the connection is real and owed its close before the
            // refusal leaves this frame - a destructor never runs for a constructor that threw.
            m_library.vtable().close(m_connection);
            m_connection = nullptr;
            throw;
        }
    }

    Host::~Host()
    {
        if (m_connection != nullptr) {
            // A leave, not a crash: close sends BYE, and Master Control derezzes what this host
            // owned. The orderly release inside Link lets the farewell land.
            m_library.vtable().close(m_connection);
        }
    }

    std::unordered_map<std::uint32_t, WorldClientLib::Body> Host::guestBodies() const
    {
        std::unordered_map<std::uint32_t, WorldClientLib::Body> placed;
        for (const auto& [creature_id, body] : m_guest_bodies) {
            if (m_placed_guests.contains(creature_id)) {
                placed.emplace(creature_id, body);
            }
        }
        return placed;
    }

    bool Host::isOwn(const std::uint32_t creature_id) const noexcept
    {
        return (creature_id >> 8u) == m_welcome.client_id && (creature_id & 0xFFu) < m_roster.creatures().size();
    }

    std::uint32_t Host::wireIdentity(const std::uint32_t index) const noexcept
    {
        // The client id is unique for the server's life and at most 2^24 hosts deep before this
        // wraps; the low byte is the roster index, whose cap is the snapshot's own.
        return (m_welcome.client_id << 8u) | (index & 0xFFu);
    }

    void Host::rezAll()
    {
        const std::vector<RosterLib::Creature>& creatures{m_roster.creatures()};
        if (creatures.size() > 256u) {
            // The low byte of the wire identity is the roster index; a 257th creature would
            // wear the first's name.
            throw std::runtime_error{"a host may wear at most 256 creatures; this roster has " + std::to_string(creatures.size())};
        }
        for (std::uint32_t index{0u}; index < creatures.size(); ++index) {
            const RosterLib::Creature& creature{creatures[index]};

            /*
                The body as the Program offered it and the Grid accepted it: the ABI's validated
                copy, re-expressed in the wire's own rows. The vertex positions are the same
                floats; the triangles and materials are the same structs under another name -
                TglRenderMaterial and LnkRezMaterial are one shape, which the wire's header
                states and pins.
            */
            std::vector<LnkRezVertex> vertices;
            vertices.reserve(creature.model.vertex_positions.size());
            for (const MathLib::Vec3& position : creature.model.vertex_positions) {
                vertices.push_back(LnkRezVertex{.position = {position.x, position.y, position.z}});
            }
            std::vector<LnkRezTriangle> triangles;
            triangles.reserve(creature.model.triangles.size());
            for (const TglRenderTriangle& triangle : creature.model.triangles) {
                triangles.push_back(LnkRezTriangle{.vertices = {triangle.vertices[0], triangle.vertices[1], triangle.vertices[2]}, .material = triangle.material});
            }
            std::vector<LnkRezMaterial> materials;
            materials.reserve(creature.model.materials.size());
            for (const TglRenderMaterial& material : creature.model.materials) {
                materials.push_back(LnkRezMaterial{.colour = {material.colour[0], material.colour[1], material.colour[2]},
                    .index_of_refraction = material.index_of_refraction,
                    .emission = {material.emission[0], material.emission[1], material.emission[2]},
                    .transmission = material.transmission});
            }

            const LnkRez rez{.creature_id = wireIdentity(index),
                .max_forward_speed = creature.body.max_forward_speed,
                .max_turn_rate = creature.body.max_turn_rate,
                .max_vocalisation_strength = creature.body.max_vocalisation_strength,
                .max_contact_count = creature.body.max_contact_count,
                .vertex_count = static_cast<std::uint32_t>(vertices.size()),
                .triangle_count = static_cast<std::uint32_t>(triangles.size()),
                .material_count = static_cast<std::uint32_t>(materials.size()),
                .segment_count = creature.model.segment_count,
                .segment_spacing = creature.model.segment_spacing,
                .max_joint_angle = creature.body.max_joint_angle,
                .max_joint_torque = creature.body.max_joint_torque};

            const LnkStatus status{m_library.vtable().send_rez(m_connection, &rez, vertices.empty() ? nullptr : vertices.data(),
                triangles.empty() ? nullptr : triangles.data(), materials.empty() ? nullptr : materials.data())};
            if (status != LNK_OK) {
                throw std::runtime_error{"Link refused to stage the rez of creature " + std::to_string(index) + ": " + WorldClientLib::statusName(status)};
            }
        }

        m_wire.flush(m_connection);
    }

    void Wire::flush(LnkClient* const connection)
    {
        std::uint8_t everything_left{0u};
        const LnkStatus status{m_link.flush(connection, &everything_left)};
        if (status != LNK_OK) {
            throw std::runtime_error{"Link could not send to Master Control: " + WorldClientLib::statusName(status)};
        }
        m_flush_pending = everything_left == 0u;
    }

    namespace
    {
        //! The reason a REFUSED names, in words - the wire's own names, the operator's language.
        [[nodiscard]] const char* refusalName(const std::uint8_t reason) noexcept
        {
            switch (reason) {
            case LNK_REFUSED_OWNED:
                return "another host wears that identity";
            case LNK_REFUSED_FULL:
                return "the world is full";
            case LNK_REFUSED_CROWDED:
                return "the spawn pad is crowded, no free spot";
            case LNK_REFUSED_BOUNDS:
                return "a declared bound or the mesh is outside what the world allows";
            default:
                return "a reason the wire should have refused";
            }
        }
    }

    bool Host::poll()
    {
        drain();
        // Handed over once: a tick made whole during act()'s drain waits here for this call.
        const bool ready{m_ready};
        m_ready = false;
        return ready;
    }

    bool Wire::poll(LnkClient* const connection, LnkMessageView& view)
    {
        // A watcher has no stream of ACTIONS to carry the rest of a partial REZ or PONG.
        if (m_flush_pending) {
            flush(connection);
        }

        for (;;) {
            const LnkStatus status{m_link.poll(connection, &view)};
            if (status == LNK_NOTHING_YET) {
                return false;
            }
            if (status == LNK_PEER_CLOSED) {
                throw std::runtime_error{"Master Control is gone: the connection closed."};
            }
            if (status != LNK_OK) {
                throw std::runtime_error{"The wire to Master Control failed: " + WorldClientLib::statusName(status)};
            }

            if (view.type != LNK_MSG_PING) {
                return true;
            }
            if (const LnkStatus pong{m_link.send_pong(connection, view.as.ping.nonce)}; pong != LNK_OK) {
                throw std::runtime_error{"Link refused to stage a PONG: " + WorldClientLib::statusName(pong)};
            }
            flush(connection);
        }
    }

    void Host::drain()
    {
        LnkMessageView view{};
        while (m_wire.poll(m_connection, view)) {
            switch (view.type) {
            case LNK_MSG_TICK_STATE:
                tell(view.as.tick_state);
                break;
            case LNK_MSG_PROPRIOCEPTION:
                feel(view.as.proprioception);
                break;
            case LNK_MSG_REZ: {
                // Another creature's body, relayed: kept for the stage, so the hosted senses meet
                // it. Our own come back too - the acknowledgement - and are not guests.
                const LnkRezView& told{view.as.rez};
                if (isOwn(told.rez.creature_id)) {
                    break;
                }
                WorldClientLib::Body body{};
                body.rez = told.rez;
                body.vertices.assign(told.vertices, told.vertices + told.rez.vertex_count);
                body.triangles.assign(told.triangles, told.triangles + told.rez.triangle_count);
                body.materials.assign(told.materials, told.materials + told.rez.material_count);
                m_departures.erase(told.rez.creature_id);
                m_pending_bodies[told.rez.creature_id] = std::move(body);
                break;
            }
            case LNK_MSG_DEREZ:
                if ((view.as.derez.tick >= m_telling_tick) && (!isOwn(view.as.derez.creature_id))) {
                    m_departures[view.as.derez.creature_id] = view.as.derez.tick;
                }
                break;
            case LNK_MSG_BYE:
                throw WorldClientLib::WorldEnded{};
            case LNK_MSG_REFUSED: {
                /*
                    The world's word on a REZ it did not honour (Link v8). Until now a host
                    learned of a refusal only by never hearing its body relayed, and ticked
                    a Program whose body would never stand. A refused own body is fatal to
                    the host - there is nothing to host - and the reason is said by name,
                    which is the whole point of the letter. A refusal naming a creature
                    this host does not own is the wire's business to have prevented; it is
                    well-formed, and ignored.
                */
                const LnkRefused& refused{view.as.refused};
                if (isOwn(refused.creature_id)) {
                    throw std::runtime_error{"Master Control refused the body of creature " + std::to_string(refused.creature_id) + " at tick "
                        + std::to_string(refused.tick) + ": " + refusalName(refused.reason) + ". There is nothing to host."};
                }
                break;
            }
            case LNK_MSG_EVENT: {
                /*
                    A scratch is a sound the hosted ears must meet - anyone's, the own bodies'
                    included: that a creature hears its own spikes drag along the Grid is the
                    owner's ruling. A vocalisation EVENT stays uninteresting here - calls are
                    carried by the rows, and the one-shot news is the spectator's cue. The cap
                    only bounds a hostile server's flood: the world sounds at most a chain's
                    worth per creature per tick.
                */
                constexpr std::size_t SCRATCHES_KEPT_MAX{2048u};
                const LnkEvent& event{view.as.event};
                // An orb gone is a pew every hosted ear must meet, sounded at the orb. At most
                // a larder's worth a tick: the world cannot empty more orbs than it holds.
                if ((event.kind == LNK_EVENT_FOOD_GONE) && (event.tick == m_telling_tick) && (m_pews_being_told.size() < LNK_TICK_STATE_MAX_FOOD)) {
                    m_pews_being_told.push_back(Stage::PewTelling{
                        .position = MathLib::Vec3{event.position[0], event.position[1], event.position[2]}, .strength = event.strength});
                }
                if ((event.kind == LNK_EVENT_SCRATCH) && (event.tick == m_telling_tick) && (m_scratches_being_told.size() < SCRATCHES_KEPT_MAX)) {
                    Stage::ScratchTelling scratch{};
                    scratch.position = MathLib::Vec3{event.position[0], event.position[1], event.position[2]};
                    scratch.strength = event.strength;
                    if (isOwn(event.creature_id)) {
                        // The stage keys a hosted body by its ABI identity: translate, as only
                        // the host can.
                        const std::vector<RosterLib::Creature>& creatures{m_roster.creatures()};
                        for (std::uint32_t index{0u}; index < creatures.size(); ++index) {
                            if (event.creature_id == wireIdentity(index)) {
                                scratch.own = true;
                                scratch.creature = creatures[index].body.creature_id;
                            }
                        }
                    } else {
                        scratch.creature = event.creature_id;
                    }
                    m_scratches_being_told.push_back(scratch);
                }
                break;
            }
            default:
                // Anything else well-formed is another client's business.
                break;
            }
        }
    }

    void Host::tell(const LnkTickStateView& view)
    {
        const std::uint64_t tick{view.header.tick};
        if ((tick < m_telling_tick) || (m_received_rows && (tick == m_telling_tick))) {
            return; // Never rewind: a stale telling is ignored, per the latest-wins rule.
        }
        m_received_rows = true; // WELCOME may name the very first snapshot.
        m_telling_tick = tick;
        m_ready = false; // A newer telling has begun: whatever was whole is no longer the latest.
        std::ranges::fill(m_progress, Progress::Missing);
        m_guests_being_told.clear();
        m_scratches_being_told.clear();
        m_pews_being_told.clear();
        // The larder, copied out of the library's borrow: the wire capped and judged it whole.
        m_foods_being_told.assign(view.foods, view.foods + ((view.foods != nullptr) ? view.header.food_count : 0u));

        const std::vector<RosterLib::Creature>& creatures{m_roster.creatures()};
        for (std::uint32_t row{0u}; row < view.header.creature_count; ++row) {
            // SAFETY of the borrow: the rows are the library's own until the next poll, and this
            // read completes inside this call.
            const LnkCreatureState& state{view.states[row]};
            const RosterLib::Pose pose{.position = MathLib::Vec3{state.position[0], state.position[1], state.position[2]}, .yaw = state.yaw, .pitch = state.pitch};
            // The chain, as the world placed it: the trailing segments' poses, in chain order.
            // The wire refused any row whose count was out of range before this read.
            std::vector<RosterLib::Pose> trail;
            const std::uint32_t trailing{(state.segment_count > 1u) ? (state.segment_count - 1u) : 0u};
            trail.reserve(trailing);
            for (std::uint32_t segment{0u}; segment < trailing; ++segment) {
                const LnkSegmentPose& placed{state.segments[segment]};
                trail.push_back(RosterLib::Pose{
                    .position = MathLib::Vec3{placed.position[0], placed.position[1], placed.position[2]}, .yaw = placed.yaw, .pitch = placed.pitch});
            }
            if (isOwn(state.creature_id)) {
                for (std::uint32_t index{0u}; index < creatures.size(); ++index) {
                    if (state.creature_id == wireIdentity(index)) {
                        if (m_progress[index] != Progress::Missing) {
                            throw std::runtime_error{
                                "Master Control sent two rows for creature " + std::to_string(state.creature_id) + " at tick " + std::to_string(tick)};
                        }
                        // The voice too: what the world sounded, clamped by its law, so the
                        // own ears hear the same call every other ear hears.
                        m_roster.tellPose(index, pose, MathLib::Vec3{state.velocity[0], state.velocity[1], state.velocity[2]}, state.vocalisation);
                        m_roster.tellTrail(index, trail);
                        m_progress[index] = Progress::Placed;
                    }
                }
            } else {
                // Everyone else: a guest the hosted senses will meet once this tick is whole.
                m_guests_being_told.push_back(Stage::GuestTelling{.creature_id = state.creature_id,
                    .pose = pose,
                    .velocity = MathLib::Vec3{state.velocity[0], state.velocity[1], state.velocity[2]},
                    .vocalisation = state.vocalisation,
                    .trail = std::move(trail)});
            }
        }
    }

    void Host::feel(const LnkProprioceptionView& view)
    {
        const LnkProprioception& letter{view.proprioception};
        if ((letter.tick != m_telling_tick) || (!isOwn(letter.creature_id))) {
            return; // A letter for another tick than the one being told: never applied out of turn.
        }

        const std::vector<RosterLib::Creature>& creatures{m_roster.creatures()};
        for (std::uint32_t index{0u}; index < creatures.size(); ++index) {
            if (letter.creature_id != wireIdentity(index)) {
                continue;
            }
            if (m_progress[index] != Progress::Placed) {
                return; // A missing row or a second letter cannot make a new tick.
            }
            if (letter.contact_count > creatures[index].body.max_contact_count) {
                throw std::runtime_error{"Master Control sent more contacts than creature " + std::to_string(index) + " can feel."};
            }
            // Body frame on the wire, body frame in the ABI: one shape, copied.
            std::vector<TglContact> contacts;
            contacts.reserve(letter.contact_count);
            for (std::uint32_t contact{0u}; contact < letter.contact_count; ++contact) {
                const LnkContact& felt{view.contacts[contact]};
                contacts.push_back(TglContact{.position = {felt.position[0], felt.position[1], felt.position[2]},
                    .impulse = {felt.impulse[0], felt.impulse[1], felt.impulse[2]},
                    .normal = {felt.normal[0], felt.normal[1], felt.normal[2]},
                    .depth = felt.depth,
                    .slip = {felt.slip[0], felt.slip[1], felt.slip[2]}});
            }
            // The servos' readings, one shape on both sides of the boundary.
            std::array<float, TGL_SEGMENTS_MAX - 1u> joint_angles{};
            std::copy(std::begin(letter.joint_angles), std::end(letter.joint_angles), joint_angles.begin());
            std::array<float, TGL_SEGMENTS_MAX - 1u> joint_torques{};
            std::copy(std::begin(letter.joint_torques), std::end(letter.joint_torques), joint_torques.begin());
            // The gut and the amphids, one shape on both sides too: left amphid's eight first.
            std::array<float, TGL_AMPHIDS * TGL_ODOUR_RECEPTORS> odour{};
            std::copy(std::begin(letter.odour), std::end(letter.odour), odour.begin());
            m_roster.tellFeel(index, letter.grounded != 0u, MathLib::Vec3{letter.specific_force[0], letter.specific_force[1], letter.specific_force[2]},
                MathLib::Vec3{letter.angular_velocity[0], letter.angular_velocity[1], letter.angular_velocity[2]}, joint_angles, joint_torques, std::move(contacts),
                letter.intake, odour);
            m_progress[index] = Progress::Felt;
        }

        if (std::ranges::all_of(m_progress, [](const Progress progress) {
                return progress == Progress::Felt;
            })) {
            m_told_tick = m_telling_tick;
            m_roster.tellTick(m_told_tick);
            m_guests = m_guests_being_told;
            m_scratches = m_scratches_being_told;
            m_foods = m_foods_being_told;
            m_pews = m_pews_being_told;
            // The drain may already have read the departure after a call. Publish changes
            // only with a whole telling so the call still has its body when the ear hears it.
            for (auto& [id, body] : m_pending_bodies) {
                m_guest_bodies[id] = std::move(body);
            }
            std::unordered_set<std::uint32_t> placed;
            bool replaced{false};
            for (const Stage::GuestTelling& guest : m_guests) {
                const std::unordered_map<std::uint32_t, WorldClientLib::Body>::const_iterator body{m_guest_bodies.find(guest.creature_id)};
                if ((body != m_guest_bodies.end()) && (!body->second.empty())) {
                    placed.insert(guest.creature_id);
                    replaced = replaced || m_pending_bodies.contains(guest.creature_id);
                }
            }
            // The snapshot still needs the shape even when a departure for the same tick
            // arrived before the last letter. Retire it when a later snapshot omits the guest.
            std::erase_if(m_departures, [this, &placed](const std::pair<const std::uint32_t, std::uint64_t>& departure) {
                if ((departure.second > m_told_tick) || placed.contains(departure.first)) {
                    return false;
                }
                m_guest_bodies.erase(departure.first);
                return true;
            });
            if (replaced || (placed != m_placed_guests)) {
                ++m_guest_shapes_generation;
            }
            m_placed_guests = std::move(placed);
            m_pending_bodies.clear();
            m_ready = true;
        }
    }

    void Host::act()
    {
        if (m_mode == Mode::Watch) {
            return;
        }
        // The world did not wait for the Program. Whatever it told while the Program thought is read
        // first, so the intent is tagged for the tick the world will step next - never for one it
        // has already stepped, which Master Control would refuse as stale, on the record.
        drain();

        // A second send for the same tick replaces that tick's ask. After a gap there was
        // no intent for the previous tick, so the wire requires zeroes in the resend.
        const std::uint64_t next_tick{m_telling_tick + 1u};
        if (m_sent_tick != next_tick) {
            if (m_sent_tick == m_telling_tick) {
                m_previous.swap(m_sent);
            } else {
                std::ranges::fill(m_previous, TglActions{});
            }
            m_sent_tick = next_tick;
        }
        const std::vector<RosterLib::Creature>& creatures{m_roster.creatures()};
        for (std::uint32_t index{0u}; index < creatures.size(); ++index) {
            const TglActions& staged{creatures[index].staged};
            const TglActions& previous{m_previous[index]};
            // The tick the world will step next: after the newest telling, whole or not - rows
            // for N+1 already here mean N+1 is stepped, and an intent for it would be stale.
            const LnkActions actions{.tick = next_tick,
                .creature_id = wireIdentity(index),
                .desired_forward_speed = staged.desired_forward_speed,
                .desired_turn_rate = staged.desired_turn_rate,
                .vocalisation_strength = staged.vocalisation_strength,
                .previous_forward_speed = previous.desired_forward_speed,
                .previous_turn_rate = previous.desired_turn_rate,
                .previous_vocalisation = previous.vocalisation_strength,
                .joint_targets = {},
                .previous_joint_targets = {},
                .reserved0 = {}};
            // The roster has already bounded the targets. Send those same values on the
            // first request and the resend. Master Control checks them again before use.
            LnkActions with_servos{actions};
            std::copy(std::begin(staged.joint_targets), std::end(staged.joint_targets), std::begin(with_servos.joint_targets));
            std::copy(std::begin(previous.joint_targets), std::end(previous.joint_targets), std::begin(with_servos.previous_joint_targets));
            const LnkStatus status{m_library.vtable().send_actions(m_connection, &with_servos)};
            if (status != LNK_OK) {
                throw std::runtime_error{"Link refused to stage ACTIONS for creature " + std::to_string(index) + ": " + WorldClientLib::statusName(status)};
            }
            m_sent[index] = staged;
        }

        m_wire.flush(m_connection);
    }

} // namespace WorldHostLib
