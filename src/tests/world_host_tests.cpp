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

/*!
    The creature host's half of a world, tested against the server's half of the same loaded
    Link: a rehearsal Master Control accepts the host, hears its REZ, tells a tick and the
    owner's letter, and hears the Program's ACTIONS back. Deviceless throughout - the roster ticks
    with no traced senses - which is exactly the part the wire host owns.
*/

#include "../acoustics.hpp"
#include "../roster.hpp"
#include "../world_client.hpp"
#include "../world_host.hpp"
#include <testing/testing.hpp>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <future>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace
{

    constexpr std::chrono::milliseconds PATIENCE{5000};

    [[nodiscard]] std::filesystem::path fixtureDirectory()
    {
        return std::filesystem::path{TGL_TEST_PROGRAM_DIR};
    }

    [[nodiscard]] RosterLib::GroundFunction flatGround()
    {
        return [](float, float) {
            return 0.0f;
        };
    }

    //! Master Control's part, scripted: it listens as the host's own world, and keeps what it hears.
    class RehearsalMasterControl {
    public:
        RehearsalMasterControl() :
            m_library(LinkLib::Library::besideExecutable())
        {
            const LnkWorldDefinition definition{WorldClientLib::worldDefinition()};
            m_world_fingerprint = m_library.vtable().world_fingerprint(&definition);
            LnkStatus status{LNK_PANIC};
            m_server = m_library.vtable().listen(0u, m_world_fingerprint, &status, nullptr, 0u);
            if ((m_server == nullptr) || (status != LNK_OK)) {
                throw std::runtime_error{"the rehearsal could not listen"};
            }
            m_port = m_library.vtable().server_port(m_server);
        }

        ~RehearsalMasterControl()
        {
            if (m_connection != nullptr) {
                m_library.vtable().close(m_connection);
            }
            if (m_server != nullptr) {
                m_library.vtable().close_server(m_server);
            }
        }

        RehearsalMasterControl(const RehearsalMasterControl&) = delete;
        RehearsalMasterControl& operator=(const RehearsalMasterControl&) = delete;
        RehearsalMasterControl(RehearsalMasterControl&&) = delete;
        RehearsalMasterControl& operator=(RehearsalMasterControl&&) = delete;

        [[nodiscard]] std::string address() const
        {
            return "127.0.0.1:" + std::to_string(m_port);
        }

        //! Accept the host, welcome it at `current_tick` as client `client_id`.
        void acceptAndWelcome(const std::uint64_t current_tick, const std::uint32_t client_id)
        {
            const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
            LnkStatus status{LNK_PANIC};
            LnkHello hello{};
            while (m_connection == nullptr) {
                m_connection = m_library.vtable().accept(m_server, 5000u, &hello, &status, nullptr, 0u);
                if (m_connection == nullptr) {
                    if (status != LNK_NOTHING_YET) {
                        throw std::runtime_error{"the rehearsal's accept failed: status " + std::to_string(status)};
                    }
                    if (std::chrono::steady_clock::now() >= deadline) {
                        throw std::runtime_error{"nobody knocked within patience"};
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds{1});
                }
            }
            if (hello.role != LNK_ROLE_CREATURE_HOST) {
                throw std::runtime_error{"the client did not come as a creature host"};
            }
            const LnkWelcome welcome{.current_tick = current_tick,
                .nominal_dt_seconds = 0.03125f,
                .client_id = client_id,
                .world_fingerprint = m_world_fingerprint,
                .reflection_attenuation = 0.9f,
                .reserved0 = {}};
            check(m_library.vtable().send_welcome(m_connection, &welcome), "send_welcome");
            flush();
        }

        //! get() joins and reports an accept failure on the test thread. Unwinding joins too.
        [[nodiscard]] std::future<void> welcome(const std::uint64_t tick)
        {
            return std::async(std::launch::async, [this, tick]() {
                acceptAndWelcome(tick, 9u);
            });
        }

        //! Ask for a PONG, then check every message before it for a forbidden ACTIONS frame.
        void checkSilentHost(WorldHostLib::Host& host)
        {
            check(m_library.vtable().send_ping(m_connection, 42u), "send_ping");
            flush();
            const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
            while (std::chrono::steady_clock::now() < deadline) {
                (void)host.poll();
                LnkMessageView view{};
                const LnkStatus status{m_library.vtable().poll(m_connection, &view)};
                if (status == LNK_OK) {
                    TEST_CHECK_EQUAL(view.type, LNK_MSG_PONG);
                    TEST_CHECK_EQUAL(view.as.pong.nonce, 42u);
                    return;
                }
                TEST_CHECK_EQUAL(status, LNK_NOTHING_YET);
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            throw std::runtime_error{"The watcher did not answer PING."};
        }

        //! Poll until a message of `type` arrives, answering PINGs, keeping what it says.
        LnkMessageView awaitMessage(const std::uint8_t type)
        {
            const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
            for (;;) {
                LnkMessageView view{};
                const LnkStatus status{m_library.vtable().poll(m_connection, &view)};
                if (status == LNK_OK) {
                    if (view.type == type) {
                        return view;
                    }
                    if (view.type == LNK_MSG_PING) {
                        check(m_library.vtable().send_pong(m_connection, view.as.ping.nonce), "send_pong");
                        flush();
                    }
                } else if (status != LNK_NOTHING_YET) {
                    throw std::runtime_error{"the rehearsal's poll failed: status " + std::to_string(status)};
                }
                if (std::chrono::steady_clock::now() >= deadline) {
                    throw std::runtime_error{"message type " + std::to_string(type) + " never arrived"};
                }
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
        }

        //! Tell one tick: one row for the creature, then its letter, in one flush.
        void tellTick(const std::uint64_t tick, const std::uint32_t creature_id, const float z, const float yaw, const bool grounded, const bool with_letter = true)
        {
            const LnkTickStateHeader header{.tick = tick, .creature_count = 1u, .food_count = 0u};
            LnkCreatureState row{};
            row.creature_id = creature_id;
            row.position[0] = 1.0f;
            row.position[1] = 0.05f;
            row.position[2] = z;
            row.yaw = yaw;
            row.velocity[2] = -0.5f;
            row.yaw_rate = 0.1f;
            row.segment_count = 1u; // A single body: the wire refuses a chain of none.
            check(m_library.vtable().send_tick_state(m_connection, &header, &row, nullptr), "send_tick_state");
            if (with_letter) {
                const std::array<LnkContact, 1> contacts{LnkContact{
                    .position = {0.0f, -0.05f, 0.0f}, .impulse = {0.0f, 0.3f, 0.0f}, .normal = {0.0f, 1.0f, 0.0f}, .depth = 0.004f, .slip = {0.0f, 0.0f, -0.5f}}};
                const LnkProprioception letter{.tick = tick,
                    .creature_id = creature_id,
                    .grounded = static_cast<std::uint8_t>(grounded ? 1u : 0u),
                    .reserved0 = {},
                    .specific_force = {0.0f, 9.81f, 0.0f},
                    .angular_velocity = {0.02f, 0.2f, -0.03f},
                    .joint_angles = {0.25f, -0.5f},
                    .joint_torques = {1.5f, -5.0f},
                    .contact_count = grounded ? 1u : 0u,
                    .intake = 0.0f,
                    .odour = {}};
                check(m_library.vtable().send_proprioception(m_connection, &letter, grounded ? contacts.data() : nullptr), "send_proprioception");
            }
            flush();
        }

        void repeatOwnRow(const std::uint32_t own, const float first, const float second)
        {
            constexpr LnkTickStateHeader HEADER{.tick = 101u, .creature_count = 2u, .food_count = 0u};
            std::array<LnkCreatureState, 2> rows{};
            rows[0].creature_id = own;
            rows[0].segment_count = 1u;
            rows[0].position[2] = first;
            rows[1] = rows[0];
            rows[1].position[2] = second;
            check(m_library.vtable().send_tick_state(m_connection, &HEADER, rows.data(), nullptr), "send_tick_state");
            tellLetter(HEADER.tick, own, true);
        }

        //! Check the reply without blocking the host while the last part of the batch arrives.
        [[nodiscard]] bool sawPong(const std::uint64_t nonce)
        {
            LnkMessageView view{};
            const LnkStatus status{m_library.vtable().poll(m_connection, &view)};
            if (status == LNK_NOTHING_YET) {
                return false;
            }
            check(status, "poll");
            TEST_CHECK_EQUAL(view.type, LNK_MSG_PONG);
            TEST_CHECK_EQUAL(view.as.pong.nonce, nonce);
            return true;
        }

        //! A new row before any replacement mesh has been offered for the old identity.
        void guestReturns(const std::uint32_t own)
        {
            constexpr LnkTickStateHeader HEADER{.tick = 103u, .creature_count = 2u, .food_count = 0u};
            std::array<LnkCreatureState, 2> rows{};
            rows[0].creature_id = own;
            rows[0].segment_count = 1u;
            rows[1].creature_id = 777u;
            rows[1].segment_count = 1u;
            check(m_library.vtable().send_tick_state(m_connection, &HEADER, rows.data(), nullptr), "send_tick_state");
            tellLetter(HEADER.tick, own, true);
        }

        //! A guest calls, then leaves. Its departure may precede the letter for the call.
        void guestCallsAndLeaves(const std::uint32_t own, const bool early_notice, const std::uint64_t departure_tick)
        {
            LnkRez rez{};
            rez.creature_id = 777u;
            rez.vertex_count = 3u;
            rez.triangle_count = 1u;
            rez.material_count = 1u;
            rez.segment_count = 1u;
            rez.max_vocalisation_strength = 1.0f;
            rez.max_contact_count = 1u;
            constexpr std::array<LnkRezVertex, 3> VERTICES{LnkRezVertex{{0.0f, 0.0f, 0.0f}}, LnkRezVertex{{1.0f, 0.0f, 0.0f}}, LnkRezVertex{{0.0f, 1.0f, 0.0f}}};
            constexpr LnkRezTriangle TRIANGLE{{0u, 1u, 2u}, 0u};
            constexpr LnkRezMaterial MATERIAL{{0.0f, 0.0f, 0.0f}, 1.5f, {1.0f, 0.0f, 0.0f}, 0.0f};
            check(m_library.vtable().send_rez(m_connection, &rez, VERTICES.data(), &TRIANGLE, &MATERIAL), "send_rez");
            constexpr LnkTickStateHeader HEADER{.tick = 101u, .creature_count = 2u, .food_count = 0u};
            std::array<LnkCreatureState, 2> rows{};
            rows[0].creature_id = own;
            rows[0].segment_count = 1u;
            rows[1].creature_id = rez.creature_id;
            rows[1].segment_count = 1u;
            rows[1].vocalisation = 0.75f;
            check(m_library.vtable().send_tick_state(m_connection, &HEADER, rows.data(), nullptr), "send_tick_state");
            LnkProprioception letter{};
            letter.tick = HEADER.tick;
            letter.creature_id = own;
            LnkDerez leave{};
            leave.tick = departure_tick;
            leave.creature_id = rez.creature_id;
            if (early_notice) {
                check(m_library.vtable().send_derez(m_connection, &leave), "send_derez");
            }
            check(m_library.vtable().send_proprioception(m_connection, &letter, nullptr), "send_proprioception");
            if (!early_notice) {
                check(m_library.vtable().send_derez(m_connection, &leave), "send_derez");
            }
            check(m_library.vtable().send_ping(m_connection, 11u), "send_ping");
            flush();
        }

        //! A telling whose one row is a chain of `segment_count`, its trail strung along +Z.
        void tellChain(const std::uint64_t tick, const std::uint32_t creature_id, const std::uint32_t segment_count)
        {
            const LnkTickStateHeader header{.tick = tick, .creature_count = 1u, .food_count = 0u};
            LnkCreatureState row{};
            row.creature_id = creature_id;
            row.position[0] = 1.0f;
            row.position[1] = 0.05f;
            row.segment_count = segment_count;
            for (std::uint32_t segment{0u}; segment + 1u < segment_count; ++segment) {
                row.segments[segment].position[0] = 1.0f;
                row.segments[segment].position[1] = 0.05f;
                row.segments[segment].position[2] = 0.3f * static_cast<float>(segment + 1u);
                row.segments[segment].yaw = 0.1f * static_cast<float>(segment + 1u);
            }
            check(m_library.vtable().send_tick_state(m_connection, &header, &row, nullptr), "send_tick_state");
            const LnkProprioception letter{.tick = tick,
                .creature_id = creature_id,
                .grounded = 1u,
                .reserved0 = {},
                .specific_force = {0.0f, 9.81f, 0.0f},
                .angular_velocity = {},
                .joint_angles = {},
                .joint_torques = {},
                .contact_count = 0u,
                .intake = 0.0f,
                .odour = {}};
            check(m_library.vtable().send_proprioception(m_connection, &letter, nullptr), "send_proprioception");
            flush();
        }

        //! A telling with two scratch EVENTs and one vocalisation EVENT between the row and
        //! the letter - the world's own order: the hosted body's slide, a guest's, and news
        //! that is the spectator's business alone.
        void tellWithScratches(const std::uint64_t tick, const std::uint32_t creature_id)
        {
            const LnkTickStateHeader header{.tick = tick, .creature_count = 1u, .food_count = 0u};
            LnkCreatureState row{};
            row.creature_id = creature_id;
            row.position[1] = 0.05f;
            row.segment_count = 1u;
            check(m_library.vtable().send_tick_state(m_connection, &header, &row, nullptr), "send_tick_state");
            const LnkEvent own{
                .tick = tick, .position = {0.25f, 0.0f, -0.5f}, .strength = 0.375f, .creature_id = creature_id, .kind = LNK_EVENT_SCRATCH, .reserved0 = {}};
            check(m_library.vtable().send_event(m_connection, &own), "send_event");
            const LnkEvent guest{.tick = tick, .position = {-2.0f, 0.0f, 1.0f}, .strength = 0.75f, .creature_id = 777u, .kind = LNK_EVENT_SCRATCH, .reserved0 = {}};
            check(m_library.vtable().send_event(m_connection, &guest), "send_event");
            const LnkEvent news{.tick = tick, .position = {0.0f, 0.0f, 0.0f}, .strength = 1.0f, .creature_id = 777u, .kind = LNK_EVENT_VOCALISATION, .reserved0 = {}};
            check(m_library.vtable().send_event(m_connection, &news), "send_event");
            const LnkProprioception letter{.tick = tick,
                .creature_id = creature_id,
                .grounded = 1u,
                .reserved0 = {},
                .specific_force = {0.0f, 9.81f, 0.0f},
                .angular_velocity = {},
                .joint_angles = {},
                .joint_torques = {},
                .contact_count = 0u,
                .intake = 0.0f,
                .odour = {}};
            check(m_library.vtable().send_proprioception(m_connection, &letter, nullptr), "send_proprioception");
            flush();
        }

        //! A telling with two orbs beside the row and, between the row and the letter, the pew of
        //! a third eaten to nothing this tick - the world's own order, as for the scratches.
        void tellWithFood(const std::uint64_t tick, const std::uint32_t creature_id)
        {
            const LnkTickStateHeader header{.tick = tick, .creature_count = 1u, .food_count = 2u};
            LnkCreatureState row{};
            row.creature_id = creature_id;
            row.position[1] = 0.05f;
            row.segment_count = 1u;
            const std::array<LnkFoodState, 2> larder{LnkFoodState{.food_id = 4u, .position = {3.0f, 0.25f, -2.0f}, .radius = 0.25f, .quantity = 1.0f},
                LnkFoodState{.food_id = 6u, .position = {-5.0f, 0.25f, 4.0f}, .radius = 0.25f, .quantity = 0.5f}};
            check(m_library.vtable().send_tick_state(m_connection, &header, &row, larder.data()), "send_tick_state");
            const LnkEvent gone{.tick = tick, .position = {1.5f, 0.25f, -1.0f}, .strength = 0.625f, .creature_id = 777u, .kind = LNK_EVENT_FOOD_GONE, .reserved0 = {}};
            check(m_library.vtable().send_event(m_connection, &gone), "send_event");
            const LnkProprioception letter{.tick = tick,
                .creature_id = creature_id,
                .grounded = 1u,
                .reserved0 = {},
                .specific_force = {0.0f, 9.81f, 0.0f},
                .angular_velocity = {},
                .joint_angles = {},
                .joint_torques = {},
                .contact_count = 0u,
                .intake = 0.0f,
                .odour = {}};
            check(m_library.vtable().send_proprioception(m_connection, &letter, nullptr), "send_proprioception");
            flush();
        }

        //! A whole telling whose letter carries a bite and two amphids' worth of distinct
        //! readings: intake 0.25, and receptor r of amphid a bound at 0.05 + 0.1r + 0.01a, so
        //! every slot says which slot it is and a swapped amphid or receptor reads wrong.
        void tellChemistry(const std::uint64_t tick, const std::uint32_t creature_id)
        {
            const LnkTickStateHeader header{.tick = tick, .creature_count = 1u, .food_count = 0u};
            LnkCreatureState row{};
            row.creature_id = creature_id;
            row.position[1] = 0.05f;
            row.segment_count = 1u;
            check(m_library.vtable().send_tick_state(m_connection, &header, &row, nullptr), "send_tick_state");
            LnkProprioception letter{.tick = tick,
                .creature_id = creature_id,
                .grounded = 1u,
                .reserved0 = {},
                .specific_force = {0.0f, 9.81f, 0.0f},
                .angular_velocity = {},
                .joint_angles = {},
                .joint_torques = {},
                .contact_count = 0u,
                .intake = 0.25f,
                .odour = {}};
            for (std::uint32_t amphid{0u}; amphid < LNK_AMPHIDS; ++amphid) {
                for (std::uint32_t receptor{0u}; receptor < LNK_ODOUR_RECEPTORS; ++receptor) {
                    letter.odour[(amphid * LNK_ODOUR_RECEPTORS) + receptor] = 0.05f + (0.1f * static_cast<float>(receptor)) + (0.01f * static_cast<float>(amphid));
                }
            }
            check(m_library.vtable().send_proprioception(m_connection, &letter, nullptr), "send_proprioception");
            flush();
        }

        //! The world's refusal of a body: the letter Link v8 carries to the one host it refused.
        void refuse(const std::uint64_t tick, const std::uint32_t creature_id, const std::uint8_t reason)
        {
            const LnkRefused refused{.tick = tick, .creature_id = creature_id, .reason = reason, .reserved0 = {}};
            check(m_library.vtable().send_refused(m_connection, &refused), "send_refused");
            flush();
        }

        //! A letter on its own, for whatever tick it claims - the stray a host must not obey.
        void tellLetter(const std::uint64_t tick, const std::uint32_t creature_id, const bool grounded, const std::uint32_t contacts = 0u)
        {
            const LnkProprioception letter{.tick = tick,
                .creature_id = creature_id,
                .grounded = static_cast<std::uint8_t>(grounded ? 1u : 0u),
                .reserved0 = {},
                .specific_force = {0.0f, 9.81f, 0.0f},
                .angular_velocity = {},
                .joint_angles = {},
                .joint_torques = {},
                .contact_count = contacts,
                .intake = 0.0f,
                .odour = {}};
            const std::array<LnkContact, LNK_CONTACTS_MAX> rows{};
            check(m_library.vtable().send_proprioception(m_connection, &letter, rows.data()), "send_proprioception");
            flush();
        }

    private:
        void check(const LnkStatus status, const char* what)
        {
            if (status != LNK_OK) {
                throw std::runtime_error{std::string{what} + " answered status " + std::to_string(status)};
            }
        }

        void flush()
        {
            std::uint8_t everything_left{0u};
            check(m_library.vtable().flush(m_connection, &everything_left), "flush");
        }

        LinkLib::Library m_library;
        LnkServer* m_server{nullptr};
        LnkClient* m_connection{nullptr};
        std::uint16_t m_port{0u};
        std::uint64_t m_world_fingerprint{0u};
    };

    [[nodiscard]] bool near(const float a, const float b, const float tolerance = 1e-5f)
    {
        return std::fabs(a - b) <= tolerance;
    }

}

TEST_CASE(nobody_listening_is_the_ruled_loud_refusal)
{
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_steady", 1u, flatGround()};
    try {
        const WorldHostLib::Host host{"127.0.0.1:1", std::chrono::milliseconds{300}, roster};
        TEST_CHECK(false);
    } catch (const std::runtime_error& error) {
        const std::string message{error.what()};
        TEST_CHECK(message.find("No Master Control") != std::string::npos);
        TEST_CHECK(message.find("is it running?") != std::string::npos);
    }
}

TEST_CASE(the_host_rezzes_its_bodies_reads_the_telling_and_sends_the_programs_intents)
{
    RehearsalMasterControl rehearsal{};
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_steady", 1u, flatGround()};

    std::thread server{[&rehearsal]() {
        rehearsal.acceptAndWelcome(100u, 9u);
    }};
    WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
    server.join();

    // Identity: the client id's, so two hosts in one world can never collide.
    TEST_CHECK_EQUAL(host.wireIdentity(0u), (9u << 8u) | 0u);
    TEST_CHECK_EQUAL(host.toldTick(), 100u);

    // The REZ carries the Program's bounds; tgl_driver_steady offers no model, so it is bodiless.
    const LnkMessageView rez{rehearsal.awaitMessage(LNK_MSG_REZ)};
    TEST_CHECK_EQUAL(rez.as.rez.rez.creature_id, host.wireIdentity(0u));
    TEST_CHECK(near(rez.as.rez.rez.max_forward_speed, roster.creatures().front().body.max_forward_speed));
    TEST_CHECK_EQUAL(rez.as.rez.rez.max_contact_count, roster.creatures().front().body.max_contact_count);
    TEST_CHECK_EQUAL(rez.as.rez.rez.vertex_count, 0u);
    TEST_CHECK_EQUAL(rez.as.rez.rez.segment_count, 1u); // A bodiless creature is a chain of one.
    TEST_CHECK_EQUAL(rez.as.rez.rez.segment_spacing, 0.0f);

    // A tick without its letter is not whole: the Programs must not tick on half a telling.
    rehearsal.tellTick(101u, host.wireIdentity(0u), 5.0f, 0.0f, true, false);
    const std::chrono::steady_clock::time_point settle{std::chrono::steady_clock::now() + std::chrono::milliseconds{100}};
    bool ready{false};
    while (std::chrono::steady_clock::now() < settle) {
        ready = ready || host.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    TEST_CHECK(!ready);
    TEST_CHECK_EQUAL(host.toldTick(), 100u);
    // The pose, though, was told: rows land as they arrive.
    TEST_CHECK(near(roster.creatures().front().pose.position.z, 5.0f));
    // And an intent sent now is tagged for the tick after the rows already here - 102 - not
    // for 101, which the world has stepped: rows for a tick are proof it is past.
    host.act();
    TEST_CHECK_EQUAL(rehearsal.awaitMessage(LNK_MSG_ACTIONS).as.actions.tick, 102u);

    // The whole telling: rows, then the letter. Now the Programs may tick.
    rehearsal.tellTick(102u, host.wireIdentity(0u), 4.5f, 0.25f, true);
    const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
    while (!host.poll()) {
        TEST_CHECK(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    TEST_CHECK_EQUAL(host.toldTick(), 102u);
    const RosterLib::Creature& creature{roster.creatures().front()};
    TEST_CHECK(near(creature.pose.position.z, 4.5f));
    TEST_CHECK(near(creature.pose.yaw, 0.25f));
    TEST_CHECK(creature.grounded);
    TEST_CHECK_EQUAL(creature.contacts.size(), static_cast<std::size_t>(1u));
    // The contact arrives whole: the face, the depth and the slip the letter carried.
    TEST_CHECK(near(creature.contacts.front().normal[1], 1.0f));
    TEST_CHECK(near(creature.contacts.front().depth, 0.004f));
    TEST_CHECK(near(creature.contacts.front().slip[2], -0.5f));
    TEST_CHECK(near(creature.specific_force.y, 9.81f));
    // The canals arrive as the letter said them, all three axes: the Grid derives nothing,
    // not the row's yaw rate (0.1) nor anything else.
    TEST_CHECK(near(creature.angular_velocity.x, 0.02f));
    TEST_CHECK(near(creature.angular_velocity.y, 0.2f));
    TEST_CHECK(near(creature.angular_velocity.z, -0.03f));
    // The servos' readings arrive as the letter said them: the Grid copies, the world judges.
    TEST_CHECK(near(creature.joint_angles[0], 0.25f));
    TEST_CHECK(near(creature.joint_angles[1], -0.5f));
    TEST_CHECK(near(creature.joint_angles[6], 0.0f));
    TEST_CHECK(near(creature.joint_torques[0], 1.5f));
    TEST_CHECK(near(creature.joint_torques[1], -5.0f));
    // Forward speed is the velocity along the facing: -0.5 m/s along -Z at yaw 0.25 projects to
    // 0.5 cos(0.25) forward.
    TEST_CHECK(near(creature.forward_speed, 0.5f * std::cos(0.25f)));

    // The Program ticks with no traced senses, and its intent goes back tagged for the next tick.
    RosterLib::NullSensesSource null_senses;
    roster.tick(null_senses);
    host.act();
    const LnkMessageView first{rehearsal.awaitMessage(LNK_MSG_ACTIONS)};
    TEST_CHECK_EQUAL(first.as.actions.tick, 103u);
    TEST_CHECK_EQUAL(first.as.actions.creature_id, host.wireIdentity(0u));
    TEST_CHECK(near(first.as.actions.desired_forward_speed, 0.5f));
    TEST_CHECK(near(first.as.actions.previous_forward_speed, 0.0f));

    // The next tick: the previous intent rides along, per the silence rules.
    rehearsal.tellTick(103u, host.wireIdentity(0u), 4.0f, 0.25f, true);
    while (!host.poll()) {
        TEST_CHECK(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    roster.tick(null_senses);
    host.act();
    const LnkMessageView second{rehearsal.awaitMessage(LNK_MSG_ACTIONS)};
    TEST_CHECK_EQUAL(second.as.actions.tick, 104u);
    TEST_CHECK(near(second.as.actions.previous_forward_speed, 0.5f));

    // A slow Program: the world told tick 104 whole while the Program was still thinking about 103.
    // The intent is tagged for the tick the world will step next - 105, not 104 - so it is never
    // refused stale; and the tick told meanwhile is not lost: the very next poll hands it over.
    roster.tick(null_senses);
    rehearsal.tellTick(104u, host.wireIdentity(0u), 3.75f, 0.25f, true);
    // No poll between the telling and the act: act alone must read it. The wire is not a clock,
    // so the act is repeated until the telling has landed - each act is an honest resend.
    std::uint64_t late_tag{0u};
    while (late_tag != 105u) {
        TEST_CHECK(std::chrono::steady_clock::now() < deadline);
        host.act();
        late_tag = rehearsal.awaitMessage(LNK_MSG_ACTIONS).as.actions.tick;
        TEST_CHECK(late_tag == 104u || late_tag == 105u);
        if (late_tag != 105u) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    }
    TEST_CHECK_EQUAL(host.toldTick(), 104u);
    TEST_CHECK(host.poll());
    TEST_CHECK(near(roster.creatures().front().pose.position.z, 3.75f));
    roster.tick(null_senses);
    host.act();
    TEST_CHECK_EQUAL(rehearsal.awaitMessage(LNK_MSG_ACTIONS).as.actions.tick, 105u);

    // A letter for a tick not being told is never applied out of turn: a stray claiming tick
    // 999 says the feet left the floor, and the body told at 104 keeps them.
    rehearsal.tellLetter(999u, host.wireIdentity(0u), false);
    const std::chrono::steady_clock::time_point stray_settle{std::chrono::steady_clock::now() + std::chrono::milliseconds{100}};
    while (std::chrono::steady_clock::now() < stray_settle) {
        TEST_CHECK(!host.poll());
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    TEST_CHECK(roster.creatures().front().grounded);
    TEST_CHECK_EQUAL(host.toldTick(), 104u);

    // And a whole telling with the feet off the floor lands as told.
    rehearsal.tellTick(105u, host.wireIdentity(0u), 3.5f, 0.25f, false);
    while (!host.poll()) {
        TEST_CHECK(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    TEST_CHECK(!roster.creatures().front().grounded);
    TEST_CHECK(roster.creatures().front().contacts.empty());
}

TEST_CASE(a_partial_pong_leaves_on_the_next_poll_without_another_ping_or_intent)
{
    // One PING and then silence. Link accepts the PONG but the first flush leaves it queued.
    struct Exchange {
        bool m_ping{true};
        std::uint32_t m_replies{0u};
        std::uint32_t m_flushes{0u};
        std::uint64_t m_queued{0u};
        std::uint64_t m_delivered{0u};
    };
    static thread_local Exchange exchange{};
    exchange = {};
    LnkClientVTable link{};
    link.poll = [](LnkClient*, LnkMessageView* view) -> LnkStatus {
        if (!exchange.m_ping) {
            return LNK_NOTHING_YET;
        }
        exchange.m_ping = false;
        view->type = LNK_MSG_PING;
        view->as.ping.nonce = 42u;
        return LNK_OK;
    };
    link.send_pong = [](LnkClient*, const std::uint64_t nonce) -> LnkStatus {
        ++exchange.m_replies;
        exchange.m_queued = nonce;
        return LNK_OK;
    };
    link.flush = [](LnkClient*, std::uint8_t* complete) -> LnkStatus {
        ++exchange.m_flushes;
        if (exchange.m_flushes == 1u) {
            *complete = 0u;
        } else {
            *complete = 1u;
            exchange.m_delivered = exchange.m_queued;
            exchange.m_queued = 0u;
        }
        return LNK_OK;
    };

    WorldHostLib::Wire wire{link};
    LnkMessageView view{};
    TEST_CHECK(!wire.poll(nullptr, view));
    TEST_CHECK_EQUAL(exchange.m_flushes, 1u);
    TEST_CHECK_EQUAL(exchange.m_queued, 42u);
    TEST_CHECK_EQUAL(exchange.m_delivered, 0u);
    TEST_CHECK(!wire.poll(nullptr, view));
    TEST_CHECK_EQUAL(exchange.m_delivered, 42u);
    TEST_CHECK_EQUAL(exchange.m_queued, 0u);
    TEST_CHECK(!wire.poll(nullptr, view));
    TEST_CHECK_EQUAL(exchange.m_replies, 1u);
    TEST_CHECK_EQUAL(exchange.m_flushes, 2u);
}

TEST_CASE(a_watcher_receives_both_views_and_sends_only_the_keepalive)
{
    class PairedViews final : public RosterLib::SensesSource {
    public:
        void fill(const RosterLib::Creature& creature, TglSenses& senses) override
        {
            TEST_CHECK_EQUAL(senses.tick, (m_calls == 0u) ? 417u : 423u);
            TEST_CHECK_EQUAL(creature.body.eye_count, 2u);
            TEST_CHECK_EQUAL(creature.body.ear_count, 2u);
            for (std::size_t index{0u}; index < m_ears.size(); ++index) {
                const TglEyeDesc& eye{creature.body.eyes[index]};
                const TglEarDesc& ear{creature.body.ears[index]};
                TEST_CHECK_EQUAL(eye.sample_count, 1u);
                TEST_CHECK_EQUAL(eye.channels, 1u);
                TEST_CHECK_EQUAL(ear.band_count, Acoustics::BAND_COUNT);
                TEST_CHECK_EQUAL(ear.bin_count, Acoustics::BIN_COUNT);
                m_eyes[index] = TglEyeView{.samples = m_light[index].data(), .sample_count = eye.sample_count, .channels = eye.channels};
                m_ears[index] = TglEarView{.energy = m_energy[index].data(),
                    .arrivals = nullptr,
                    .arrival_count = 0u,
                    .band_count = ear.band_count,
                    .bin_count = ear.bin_count,
                    .reserved0 = 0u};
            }
            m_light[0][0] = (m_calls == 0u) ? 0.25f : 0.625f;
            m_light[1][0] = 0.5f;
            m_energy[0][1] = 0.125f;
            m_energy[0][Acoustics::BIN_COUNT + 3u] = 0.125f;
            m_energy[0].back() = (m_calls == 0u) ? 0.5f : 0.125f;
            m_energy[1][0] = 1.0f;
            senses.eye_count = creature.body.eye_count;
            senses.eyes = m_eyes.data();
            senses.ear_count = creature.body.ear_count;
            senses.ears = m_ears.data();
            ++m_calls;
        }

        std::uint64_t m_calls{0u};

    private:
        alignas(16) std::array<std::array<float, 4>, 2> m_light{};
        alignas(16) std::array<std::array<float, Acoustics::BAND_COUNT * Acoustics::BIN_COUNT>, 2> m_energy{};
        std::array<TglEyeView, 2> m_eyes{};
        std::array<TglEarView, 2> m_ears{};
    };

    const auto run = [](const std::string_view option, const bool sample) {
        WorldHostLib::ProgramChoice program;
        program.select(option, sample ? "tgl_watcher" : "tgl_driver_steady");
        RehearsalMasterControl rehearsal{};
        RosterLib::Roster roster{sample ? std::filesystem::path{TGL_WATCHER_DIR} : fixtureDirectory(), program.identifier(), 1u, flatGround()};
        std::future<void> server{rehearsal.welcome(400u)};
        WorldHostLib::Host host{program.connect(rehearsal.address(), PATIENCE, roster)};
        server.get();
        (void)rehearsal.awaitMessage(LNK_MSG_REZ);
        rehearsal.tellWithFood(417u, host.wireIdentity(0u));
        const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
        while (!host.poll()) {
            TEST_CHECK(std::chrono::steady_clock::now() < deadline);
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        TEST_CHECK_EQUAL(host.foods().size(), 2u);
        TEST_CHECK_EQUAL(host.pews().size(), 1u);
        PairedViews source;
        roster.tick(source);
        TEST_CHECK_EQUAL(source.m_calls, 1u);
        TEST_CHECK_EQUAL(roster.creatures().front().staged.desired_forward_speed, sample ? 0.0f : 0.5f);
        host.act();
        if (option == "--program") {
            TEST_CHECK_EQUAL(rehearsal.awaitMessage(LNK_MSG_ACTIONS).as.actions.desired_forward_speed, 0.5f);
        }
        if (sample) {
            // The report must use the final pair, even when world ticks were skipped.
            rehearsal.tellWithFood(423u, host.wireIdentity(0u));
            while (!host.poll()) {
                TEST_CHECK(std::chrono::steady_clock::now() < deadline);
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            roster.tick(source);
            TEST_CHECK_EQUAL(source.m_calls, 2u);
            host.act();
        }
        rehearsal.checkSilentHost(host);
    };
    run("--watch", true);
    run("--watch", false);
    run("--program", false);
}

TEST_CASE(a_departure_after_a_call_preserves_the_shape_that_sounded_it)
{
    for (const bool early_notice : {true, false}) {
        for (const std::uint64_t departure_tick : {101u, 102u}) {
            RehearsalMasterControl rehearsal{};
            RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_steady", 1u, flatGround()};
            std::future<void> server{rehearsal.welcome(100u)};
            WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
            server.get();
            (void)rehearsal.awaitMessage(LNK_MSG_REZ);

            rehearsal.guestCallsAndLeaves(host.wireIdentity(0u), early_notice, departure_tick);
            const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
            bool whole{false};
            bool answered{false};
            while ((!whole) || (!answered)) {
                whole = host.poll() || whole;
                answered = answered || rehearsal.sawPong(11u);
                TEST_CHECK(std::chrono::steady_clock::now() < deadline);
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            TEST_CHECK_EQUAL(host.guests().size(), 1u);
            TEST_CHECK_EQUAL(host.guests().front().vocalisation, 0.75f);
            TEST_CHECK(host.guestBodies().contains(777u));
            TEST_CHECK(!host.guestBodies().at(777u).empty());
            const std::uint64_t generation{host.guestShapesGeneration()};
            rehearsal.tellTick(102u, host.wireIdentity(0u), 5.0f, 0.0f, true);
            while (!host.poll()) {
                TEST_CHECK(std::chrono::steady_clock::now() < deadline);
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            TEST_CHECK(host.guests().empty());
            TEST_CHECK(host.guestBodies().empty());
            TEST_CHECK(host.guestShapesGeneration() > generation);

            rehearsal.guestReturns(host.wireIdentity(0u));
            while (!host.poll()) {
                TEST_CHECK(std::chrono::steady_clock::now() < deadline);
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            TEST_CHECK_EQUAL(host.guests().size(), 1u);
            TEST_CHECK_EQUAL(host.guests().front().creature_id, 777u);
            TEST_CHECK(host.guestBodies().empty());
        }
    }
}

TEST_CASE(a_duplicate_own_row_is_refused_before_it_can_overwrite_the_pose)
{
    for (const float first : {4.0f, 9.0f}) {
        RehearsalMasterControl rehearsal{};
        RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_steady", 1u, flatGround()};
        std::future<void> server{rehearsal.welcome(100u)};
        WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
        server.get();
        (void)rehearsal.awaitMessage(LNK_MSG_REZ);
        rehearsal.repeatOwnRow(host.wireIdentity(0u), first, 13.0f - first);
        const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
        std::string refusal;
        try {
            while ((!host.poll()) && (std::chrono::steady_clock::now() < deadline)) {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
        } catch (const std::runtime_error& error) {
            refusal = error.what();
        }
        TEST_CHECK(refusal.find("two rows") != std::string::npos);
        TEST_CHECK_EQUAL(roster.creatures().front().pose.position.z, first);
        TEST_CHECK_EQUAL(host.toldTick(), 100u);
    }
}

TEST_CASE(the_first_whole_snapshot_can_share_the_welcome_tick)
{
    RehearsalMasterControl rehearsal{};
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_steady", 1u, flatGround()};
    std::future<void> server{rehearsal.welcome(100u)};
    WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
    server.get();
    (void)rehearsal.awaitMessage(LNK_MSG_REZ);
    rehearsal.tellTick(100u, host.wireIdentity(0u), 5.0f, 0.0f, true);
    const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
    while (!host.poll()) {
        TEST_CHECK(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    TEST_CHECK_EQUAL(roster.creatures().front().pose.position.z, 5.0f);
    TEST_CHECK(!host.poll());
}

TEST_CASE(the_wire_limit_does_not_override_a_bodys_smaller_touch_limit)
{
    RehearsalMasterControl rehearsal{};
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_steady", 1u, flatGround()};
    std::future<void> server{rehearsal.welcome(100u)};
    WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
    server.get();
    (void)rehearsal.awaitMessage(LNK_MSG_REZ);

    const std::uint32_t count{roster.creatures().front().body.max_contact_count + 1u};
    TEST_CHECK(count <= LNK_CONTACTS_MAX);
    rehearsal.tellTick(101u, host.wireIdentity(0u), 5.0f, 0.0f, true, false);
    rehearsal.tellLetter(101u, host.wireIdentity(0u), true, count);
    const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
    std::string refusal;
    try {
        while ((!host.poll()) && (std::chrono::steady_clock::now() < deadline)) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    } catch (const std::runtime_error& error) {
        refusal = error.what();
    }
    TEST_CHECK(refusal.find("contacts") != std::string::npos);
    TEST_CHECK(roster.creatures().front().contacts.empty());
}

TEST_CASE(an_intent_resends_only_the_previous_world_ticks_request)
{
    RehearsalMasterControl rehearsal{};
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_tick_speed", 1u, flatGround()};
    std::future<void> server{rehearsal.welcome(100u)};
    WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
    server.get();
    (void)rehearsal.awaitMessage(LNK_MSG_REZ);

    RosterLib::NullSensesSource source;
    const auto turn = [&](const std::uint64_t tick) {
        rehearsal.tellTick(tick, host.wireIdentity(0u), 5.0f, 0.0f, true);
        const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
        while (!host.poll()) {
            TEST_CHECK(std::chrono::steady_clock::now() < deadline);
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        roster.tick(source);
        host.act();
        return rehearsal.awaitMessage(LNK_MSG_ACTIONS).as.actions;
    };
    TEST_CHECK_EQUAL(turn(101u).desired_forward_speed, 101.0f / 256.0f);
    roster.tick(source); // A different request for the same tick.
    host.act();
    const LnkActions replacement{rehearsal.awaitMessage(LNK_MSG_ACTIONS).as.actions};
    TEST_CHECK_EQUAL(replacement.tick, 102u);
    TEST_CHECK_EQUAL(replacement.previous_forward_speed, 0.0f);
    TEST_CHECK_EQUAL(replacement.desired_forward_speed, 102.0f / 256.0f);
    TEST_CHECK_EQUAL(turn(102u).previous_forward_speed, replacement.desired_forward_speed);
    const LnkActions after_gap{turn(104u)};
    TEST_CHECK_EQUAL(after_gap.previous_forward_speed, 0.0f);
    TEST_CHECK_EQUAL(after_gap.desired_forward_speed, 104.0f / 256.0f);
}

TEST_CASE(a_letter_needs_its_own_row_and_can_complete_a_tick_only_once)
{
    RehearsalMasterControl rehearsal{};
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_steady", 1u, flatGround()};
    std::future<void> server{rehearsal.welcome(100u)};
    WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
    server.get();
    (void)rehearsal.awaitMessage(LNK_MSG_REZ);

    // The following row proves every earlier letter has arrived, even on a slow machine.
    const auto wait_for_row = [&](const float z) {
        const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
        do {
            TEST_CHECK(!host.poll());
            TEST_CHECK(std::chrono::steady_clock::now() < deadline);
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        } while (roster.creatures().front().pose.position.z != z);
    };
    const std::uint32_t own{host.wireIdentity(0u)};
    rehearsal.tellLetter(100u, own, false); // WELCOME is no row.
    rehearsal.tellTick(101u, 777u, 5.0f, 0.0f, true, false);
    rehearsal.tellLetter(101u, own, false); // Only a guest was placed.
    rehearsal.tellTick(102u, own, 4.0f, 0.0f, true, false);
    wait_for_row(4.0f);
    TEST_CHECK_EQUAL(host.toldTick(), 100u);
    TEST_CHECK(roster.creatures().front().grounded);

    rehearsal.tellLetter(102u, own, true);
    const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
    while (!host.poll()) {
        TEST_CHECK(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    TEST_CHECK_EQUAL(host.toldTick(), 102u);
    rehearsal.tellLetter(102u, own, false);
    rehearsal.tellTick(103u, own, 3.0f, 0.0f, true, false);
    wait_for_row(3.0f);
    TEST_CHECK(roster.creatures().front().grounded);
}

TEST_CASE(a_master_control_from_a_different_world_refuses_the_host)
{
    // The rehearsal listens as another world by lying to Link about its fingerprint.
    class OtherWorld {
    public:
        OtherWorld() :
            m_library(LinkLib::Library::besideExecutable())
        {
            LnkStatus status{LNK_PANIC};
            m_server = m_library.vtable().listen(0u, 0xBAD5EEDu, &status, nullptr, 0u);
            m_port = m_library.vtable().server_port(m_server);
        }
        ~OtherWorld()
        {
            m_library.vtable().close_server(m_server);
        }
        OtherWorld(const OtherWorld&) = delete;
        OtherWorld& operator=(const OtherWorld&) = delete;
        OtherWorld(OtherWorld&&) = delete;
        OtherWorld& operator=(OtherWorld&&) = delete;
        [[nodiscard]] std::string address() const
        {
            return "127.0.0.1:" + std::to_string(m_port);
        }
        void refuseOne()
        {
            const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
            LnkStatus status{LNK_PANIC};
            LnkHello hello{};
            for (;;) {
                LnkClient* const knock{m_library.vtable().accept(m_server, 5000u, &hello, &status, nullptr, 0u)};
                if (knock != nullptr) {
                    m_library.vtable().close(knock);
                    throw std::runtime_error{"a host from another world was let in"};
                }
                if (status == LNK_REFUSED) {
                    return;
                }
                if (std::chrono::steady_clock::now() >= deadline) {
                    throw std::runtime_error{"nobody knocked"};
                }
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
        }

    private:
        LinkLib::Library m_library;
        LnkServer* m_server{nullptr};
        std::uint16_t m_port{0u};
    } other_world{};

    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_steady", 1u, flatGround()};
    std::thread server{[&other_world]() {
        other_world.refuseOne();
    }};
    try {
        const WorldHostLib::Host host{other_world.address(), PATIENCE, roster};
        TEST_CHECK(false);
    } catch (const std::runtime_error& error) {
        const std::string message{error.what()};
        TEST_CHECK(message.find("refused this host") != std::string::npos);
        TEST_CHECK(message.find("different world") != std::string::npos);
    }
    server.join();
}

TEST_CASE(a_scratch_told_by_the_world_reaches_the_host_with_its_teller_named)
{
    RehearsalMasterControl rehearsal{};
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_chained", 1u, flatGround()};

    std::thread server{[&rehearsal]() {
        rehearsal.acceptAndWelcome(100u, 9u);
    }};
    WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
    server.join();
    (void)rehearsal.awaitMessage(LNK_MSG_REZ);

    // Before any telling is whole, nothing has scraped.
    TEST_CHECK(host.scratches().empty());

    rehearsal.tellWithScratches(101u, host.wireIdentity(0u));
    const std::chrono::steady_clock::time_point settle{std::chrono::steady_clock::now() + std::chrono::milliseconds{500}};
    bool ready{false};
    while (!ready && (std::chrono::steady_clock::now() < settle)) {
        ready = host.poll();
    }
    TEST_CHECK(ready);

    // Two scratches, in the world's order: the hosted body's own first, translated to its
    // ABI identity; the guest's second, wire-named. The vocalisation EVENT reached nobody
    // here - calls are carried by the rows.
    const std::vector<Stage::ScratchTelling>& scratches{host.scratches()};
    TEST_CHECK_EQUAL(scratches.size(), static_cast<std::size_t>(2u));
    TEST_CHECK(scratches[0].own);
    TEST_CHECK_EQUAL(scratches[0].creature, roster.creatures().front().body.creature_id);
    TEST_CHECK(near(scratches[0].position.x, 0.25f));
    TEST_CHECK(near(scratches[0].position.z, -0.5f));
    TEST_CHECK(near(scratches[0].strength, 0.375f));
    TEST_CHECK(!scratches[1].own);
    TEST_CHECK_EQUAL(scratches[1].creature, static_cast<std::uint64_t>(777u));
    TEST_CHECK(near(scratches[1].strength, 0.75f));
}

TEST_CASE(the_orbs_and_a_pew_told_by_the_world_reach_the_host_for_the_senses)
{
    RehearsalMasterControl rehearsal{};
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_chained", 1u, flatGround()};

    std::thread server{[&rehearsal]() {
        rehearsal.acceptAndWelcome(100u, 9u);
    }};
    WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
    server.join();
    (void)rehearsal.awaitMessage(LNK_MSG_REZ);
    TEST_CHECK(host.foods().empty());
    TEST_CHECK(host.pews().empty());

    const auto await_whole = [&host]() {
        const std::chrono::steady_clock::time_point settle{std::chrono::steady_clock::now() + std::chrono::milliseconds{500}};
        bool ready{false};
        while (!ready && (std::chrono::steady_clock::now() < settle)) {
            ready = host.poll();
        }
        return ready;
    };

    // The larder and the pew, once the telling is whole: the orbs for the stage, the pew for
    // every hosted ear, sounded at the orb's centre as loudly as the world said.
    rehearsal.tellWithFood(101u, host.wireIdentity(0u));
    TEST_CHECK(await_whole());
    TEST_CHECK_EQUAL(host.foods().size(), static_cast<std::size_t>(2u));
    TEST_CHECK_EQUAL(host.foods()[1].food_id, 6u);
    TEST_CHECK(near(host.foods()[1].quantity, 0.5f));
    TEST_CHECK_EQUAL(host.pews().size(), static_cast<std::size_t>(1u));
    TEST_CHECK(near(host.pews()[0].position.x, 1.5f));
    TEST_CHECK(near(host.pews()[0].position.z, -1.0f));
    TEST_CHECK(near(host.pews()[0].strength, 0.625f));

    // The next whole telling holds no food and sounds no pew: both are gone, nothing chirps on.
    rehearsal.tellTick(102u, host.wireIdentity(0u), 0.0f, 0.0f, true);
    TEST_CHECK(await_whole());
    TEST_CHECK(host.foods().empty());
    TEST_CHECK(host.pews().empty());
}

TEST_CASE(a_refused_body_is_said_out_loud_by_name_and_the_host_stops_waiting)
{
    RehearsalMasterControl rehearsal{};
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_chained", 1u, flatGround()};

    std::thread server{[&rehearsal]() {
        rehearsal.acceptAndWelcome(100u, 9u);
    }};
    WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
    server.join();
    (void)rehearsal.awaitMessage(LNK_MSG_REZ);

    // A refusal naming somebody else's creature is not this host's business.
    rehearsal.refuse(100u, 777u, LNK_REFUSED_FULL);
    const std::chrono::steady_clock::time_point settle{std::chrono::steady_clock::now() + std::chrono::milliseconds{300}};
    while (std::chrono::steady_clock::now() < settle) {
        (void)host.poll();
    }

    // The world refuses this host's own body: the host says why, by name, and stops - there
    // is nothing to host, and ticking a Program without a body would go on for ever,
    // learning nothing.
    rehearsal.refuse(100u, host.wireIdentity(0u), LNK_REFUSED_OWNED);
    std::string said;
    const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + std::chrono::milliseconds{2000}};
    while (said.empty() && (std::chrono::steady_clock::now() < deadline)) {
        try {
            (void)host.poll();
        } catch (const std::runtime_error& refusal) {
            said = refusal.what();
        }
    }
    TEST_CHECK(said.find("refused the body of creature " + std::to_string(host.wireIdentity(0u))) != std::string::npos);
    TEST_CHECK(said.find("another host wears that identity") != std::string::npos);
    TEST_CHECK(said.find("tick 100") != std::string::npos);
}

TEST_CASE(a_chain_told_by_the_world_reaches_the_roster_as_its_trail)
{
    RehearsalMasterControl rehearsal{};
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_chained", 1u, flatGround()};

    std::thread server{[&rehearsal]() {
        rehearsal.acceptAndWelcome(100u, 9u);
    }};
    WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
    server.join();

    // The REZ carries the chain the Program declared.
    const LnkMessageView rez{rehearsal.awaitMessage(LNK_MSG_REZ)};
    TEST_CHECK_EQUAL(rez.as.rez.rez.segment_count, 4u);
    TEST_CHECK(near(rez.as.rez.rez.segment_spacing, 0.3f));

    // The world places the trail; the host hands it to the roster beside the pose.
    rehearsal.tellChain(101u, host.wireIdentity(0u), 4u);
    const std::chrono::steady_clock::time_point settle{std::chrono::steady_clock::now() + std::chrono::milliseconds{500}};
    bool ready{false};
    while (!ready && (std::chrono::steady_clock::now() < settle)) {
        ready = host.poll();
    }
    TEST_CHECK(ready);
    const RosterLib::Creature& creature{roster.creatures().front()};
    TEST_CHECK_EQUAL(creature.trail.size(), 3u);
    for (std::size_t segment{0u}; segment < creature.trail.size(); ++segment) {
        TEST_CHECK(near(creature.trail[segment].position.z, 0.3f * static_cast<float>(segment + 1u)));
        TEST_CHECK(near(creature.trail[segment].yaw, 0.1f * static_cast<float>(segment + 1u)));
    }
}

TEST_CASE(the_letters_intake_and_odour_reach_the_program_as_the_world_said_them)
{
    /*
        Chemoreception is the world's to compute and the Grid's only to carry: what the body
        swallowed and what its two amphids smell arrive in the letter, and the Program must read
        exactly those numbers in TglSenses - every slot where the letter put it, left amphid
        first, nothing rescaled, nothing derived.
    */
    class RecordingSource final : public RosterLib::SensesSource {
    public:
        void fill(const RosterLib::Creature&, TglSenses& senses) override
        {
            seen = senses;
            ++calls;
        }

        TglSenses seen{};
        std::uint32_t calls{0u};
    };

    RehearsalMasterControl rehearsal{};
    RosterLib::Roster roster{fixtureDirectory(), "tgl_driver_steady", 1u, flatGround()};

    std::thread server{[&rehearsal]() {
        rehearsal.acceptAndWelcome(100u, 9u);
    }};
    WorldHostLib::Host host{rehearsal.address(), PATIENCE, roster};
    server.join();
    static_cast<void>(rehearsal.awaitMessage(LNK_MSG_REZ));

    rehearsal.tellChemistry(101u, host.wireIdentity(0u));
    const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
    bool ready{false};
    while (!ready && (std::chrono::steady_clock::now() < deadline)) {
        ready = host.poll();
    }
    TEST_CHECK(ready);

    // The source sees the senses after the roster has set everything the letter carries and just
    // before the Program is called with them, so what it records is what the Program reads.
    RecordingSource source;
    roster.tick(source);
    TEST_CHECK_EQUAL(source.calls, 1u);
    TEST_CHECK_EQUAL(source.seen.tick, 101u);
    TEST_CHECK_EQUAL(source.seen.intake, 0.25f);
    for (std::uint32_t amphid{0u}; amphid < TGL_AMPHIDS; ++amphid) {
        for (std::uint32_t receptor{0u}; receptor < TGL_ODOUR_RECEPTORS; ++receptor) {
            TEST_CHECK_EQUAL(source.seen.odour[amphid][receptor], 0.05f + (0.1f * static_cast<float>(receptor)) + (0.01f * static_cast<float>(amphid)));
        }
    }
}

int main()
{
    return static_cast<int>(TestingLib::runAll());
}
