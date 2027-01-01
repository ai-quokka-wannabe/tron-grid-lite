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

/*
    The spectator's half of a world, tested with the server's half of the same loaded library:
    the test plays Master Control through Link's own vtable, which is the first C++ code ever to
    call the server surface — and exactly why that surface exists, because a test server written
    by hand in C++ would be the second implementation of the wire this organisation forbids.

    Deviceless throughout: a world's tellings need no GPU to be believed or disbelieved.
*/

#include "../link_library.hpp"
#include "../world_client.hpp"
#include <testing/testing.hpp>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <future>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace
{

    constexpr std::chrono::milliseconds PATIENCE{5000};
    using Recorder = std::unique_ptr<LnkClient, decltype(LnkClientVTable::close)>;

    [[nodiscard]] Recorder recordDisk(const LnkClientVTable& link, const std::string& path, const std::uint64_t first_tick, const float dt)
    {
        const LnkWorldDefinition definition{WorldClientLib::worldDefinition()};
        const std::uint64_t fingerprint{link.world_fingerprint(&definition)};
        LnkStatus status{LNK_PANIC};
        Recorder recorder{link.record_open(path.c_str(), fingerprint, first_tick, dt, 0.75f, 0u, &status, nullptr, 0u), link.close};
        TEST_CHECK_EQUAL(status, LNK_OK);
        TEST_CHECK(recorder != nullptr);
        return recorder;
    }

    /*!
        A file in the temporary directory that is removed when the test leaves its scope, by any
        path - a failed check or an exception included - so no run leaves a Disk behind. Declared
        before whatever reads the file, it outlives the reader and the file is closed when it goes.
    */
    class TemporaryFile {
    public:
        explicit TemporaryFile(const std::string& name)
        {
            const std::filesystem::path base{std::filesystem::temp_directory_path()};
            for (std::uint32_t attempt{0u}; attempt < 1000u; ++attempt) {
                m_path = base / ("tgl-replay-" + std::to_string(attempt)) / name;
                if (std::filesystem::create_directory(m_path.parent_path())) {
                    return;
                }
            }
            throw std::runtime_error{"Could not reserve a directory for the Disk."};
        }

        ~TemporaryFile()
        {
            std::error_code ignored;
            std::filesystem::remove(m_path, ignored);
            std::filesystem::remove(m_path.parent_path(), ignored);
        }

        TemporaryFile(const TemporaryFile&) = delete;
        TemporaryFile& operator=(const TemporaryFile&) = delete;
        TemporaryFile(TemporaryFile&&) = delete;
        TemporaryFile& operator=(TemporaryFile&&) = delete;

        //! The file's full path.
        [[nodiscard]] const std::filesystem::path& path() const
        {
            return m_path;
        }

    private:
        std::filesystem::path m_path; //!< Where the file lives.
    };

    //! Master Control's part, scripted: a listening vtable and the will to answer one client.
    class RehearsalMasterControl {
    public:
        //! Listens as the given world - the client's own by default, or a skewed one on purpose.
        explicit RehearsalMasterControl(const std::uint64_t fingerprint_skew = 0u) :
            m_library(LinkLib::Library::besideExecutable())
        {
            const LnkWorldDefinition definition{WorldClientLib::worldDefinition()};
            m_world_fingerprint = m_library.vtable().world_fingerprint(&definition) + fingerprint_skew;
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

        //! Waits for the one client, walks its handshake, and welcomes it at the given tick.
        void acceptAndWelcome(const std::uint64_t current_tick)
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

            if (hello.role != LNK_ROLE_SPECTATOR) {
                throw std::runtime_error{"the client did not come as a spectator"};
            }

            const LnkWelcome welcome{.current_tick = current_tick,
                .nominal_dt_seconds = 0.03125f,
                .client_id = 1u,
                .world_fingerprint = m_world_fingerprint,
                .reflection_attenuation = 0.9f,
                .reserved0 = {}};
            check(m_library.vtable().send_welcome(m_connection, &welcome), "send_welcome");
            flush();
        }

        //! The door's half of the world check: the knock must end in LNK_REFUSED, never a citizen.
        void expectRefusal()
        {
            const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
            LnkStatus status{LNK_PANIC};
            LnkHello hello{};
            std::array<char, 256> detail{};
            for (;;) {
                LnkClient* const knock{m_library.vtable().accept(m_server, 5000u, &hello, &status, detail.data(), static_cast<std::uint32_t>(detail.size()))};
                if (knock != nullptr) {
                    m_library.vtable().close(knock);
                    throw std::runtime_error{"a citizen of another world was let in"};
                }
                if (status == LNK_REFUSED) {
                    if (std::string{detail.data()}.find("different world") == std::string::npos) {
                        throw std::runtime_error{"refused for the wrong reason: " + std::string{detail.data()}};
                    }
                    return;
                }
                if (status != LNK_NOTHING_YET) {
                    throw std::runtime_error{"the rehearsal's accept failed: status " + std::to_string(status)};
                }
                if (std::chrono::steady_clock::now() >= deadline) {
                    throw std::runtime_error{"nobody knocked within patience"};
                }
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
        }

        void tellTick(const std::uint64_t tick, const std::vector<LnkCreatureState>& rows, const std::vector<LnkFoodState>& foods = {})
        {
            const LnkTickStateHeader header{
                .tick = tick, .creature_count = static_cast<std::uint32_t>(rows.size()), .food_count = static_cast<std::uint32_t>(foods.size())};
            check(m_library.vtable().send_tick_state(m_connection, &header, rows.empty() ? nullptr : rows.data(), foods.empty() ? nullptr : foods.data()),
                "send_tick_state");
            flush();
        }

        void tellEvent(const LnkEvent& event)
        {
            check(m_library.vtable().send_event(m_connection, &event), "send_event");
            flush();
        }

        void tellDerez(const LnkDerez& derez)
        {
            check(m_library.vtable().send_derez(m_connection, &derez), "send_derez");
            flush();
        }

        //! The keepalive's opening move: PING, and the citizen owes a PONG.
        void ping(const std::uint64_t nonce)
        {
            check(m_library.vtable().send_ping(m_connection, nonce), "send_ping");
            flush();
        }

        //! One poll: true when the PONG answering `nonce` arrived with it.
        [[nodiscard]] bool sawPong(const std::uint64_t nonce)
        {
            LnkMessageView view{};
            const LnkStatus status{m_library.vtable().poll(m_connection, &view)};
            if ((status != LNK_OK) && (status != LNK_NOTHING_YET)) {
                throw std::runtime_error{"the rehearsal's poll failed awaiting the PONG: status " + std::to_string(status)};
            }
            return (status == LNK_OK) && (view.type == LNK_MSG_PONG) && (view.as.pong.nonce == nonce);
        }

        //! Ends the world the courteous way: BYE, then the socket closes.
        void endTheWorld()
        {
            m_library.vtable().close(m_connection);
            m_connection = nullptr;
        }

    private:
        static void check(const LnkStatus status, const char* const what)
        {
            if (status != LNK_OK) {
                throw std::runtime_error{std::string{"the rehearsal's "} + what + " answered status " + std::to_string(status)};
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

    //! Polls the client until its world reaches the wanted tick, within patience.
    void pollUntilTick(WorldClientLib::Client& client, const std::uint64_t tick)
    {
        const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
        while (client.tick() < tick) {
            client.poll();
            if (std::chrono::steady_clock::now() >= deadline) {
                throw std::runtime_error{"tick " + std::to_string(tick) + " never arrived"};
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    }

    [[nodiscard]] LnkCreatureState creature(const std::uint32_t creature_id, const float x, const float yaw)
    {
        LnkCreatureState state{};
        state.creature_id = creature_id;
        state.segment_count = 1u; // A single body: the wire refuses a chain of none.
        state.position[0] = x;
        state.position[1] = 1.0f;
        state.yaw = yaw;
        return state;
    }

}

TEST_CASE(nobody_listening_is_the_ruled_loud_refusal)
{
    try {
        const WorldClientLib::Client client{"127.0.0.1:1", std::chrono::milliseconds{300}};
        TEST_CHECK(false);
    } catch (const std::runtime_error& error) {
        const std::string message{error.what()};
        TEST_CHECK(message.find("Master Control") != std::string::npos);
        TEST_CHECK(message.find("127.0.0.1:1") != std::string::npos);
        TEST_CHECK(message.find("is it running?") != std::string::npos);
    }
}

TEST_CASE(a_master_control_from_a_different_world_is_refused_in_words)
{
    RehearsalMasterControl other_world{1u};

    // A future from std::async joins even if connecting fails. get() reports a server failure here.
    std::future<void> server{std::async(std::launch::async, &RehearsalMasterControl::expectRefusal, &other_world)};
    try {
        const WorldClientLib::Client client{other_world.address(), PATIENCE};
        TEST_CHECK(false);
    } catch (const std::runtime_error& error) {
        const std::string message{error.what()};
        TEST_CHECK(message.find("refused this Grid") != std::string::npos);
        TEST_CHECK(message.find("different world") != std::string::npos);
    }
    server.get();
}

TEST_CASE(clu_replays_a_disk_paced_by_its_dt_and_stands_still_at_its_end)
{
    /*
        A Disk written through the loaded library's own record_open - three ticks a creature
        walks, then the farewell - and played back by the same client that watches a live
        world. The pacing is the recorded dt: the first telling lands at once, the second only
        after a tick's worth of wall clock, and the end of the Disk is a standing world, never a
        thrown one.
    */
    LinkLib::Library library{LinkLib::Library::besideExecutable()};
    const TemporaryFile disk_file{"tgl-clu-test.disk"};
    const std::filesystem::path& disk{disk_file.path()};
    const std::string path{disk.string()};

    {
        const Recorder recorder{recordDisk(library.vtable(), path, 10u, 0.1f)};
        for (std::uint64_t tick{11u}; tick <= 13u; ++tick) {
            const LnkTickStateHeader header{.tick = tick, .creature_count = 1u, .food_count = 1u};
            const LnkCreatureState row{.creature_id = 7u,
                .position = {static_cast<float>(tick), 0.05f, 0.0f},
                .yaw = 0.0f,
                .pitch = 0.0f,
                .velocity = {1.0f, 0.0f, 0.0f},
                .yaw_rate = 0.0f,
                .vocalisation = 0.0f,
                .segment_count = 1u, // A single body: the wire refuses a chain of none.
                .segments = {}};
            // An orb on the Disk too, shrinking a bite a tick: Clu draws the food it recorded.
            const LnkFoodState orb{.food_id = 5u, .position = {2.0f, 0.25f, 2.0f}, .radius = 0.25f, .quantity = 1.0f - (0.1f * static_cast<float>(tick - 11u))};
            TEST_CHECK_EQUAL(library.vtable().send_tick_state(recorder.get(), &header, &row, &orb), LNK_OK);
        }
        std::uint8_t everything_left{0u};
        TEST_CHECK_EQUAL(library.vtable().flush(recorder.get(), &everything_left), LNK_OK);
    }

    WorldClientLib::Client clu{disk};
    TEST_CHECK(clu.replaying());
    TEST_CHECK_EQUAL(clu.welcome().current_tick, 10u);
    TEST_CHECK_CLOSE(clu.welcome().nominal_dt_seconds, 0.1f, 1e-6f);
    // The world's reflection attenuation travels in the Disk's header, so a replay perceives the
    // world with the number it was recorded under (protocol v13).
    TEST_CHECK_EQUAL(clu.welcome().reflection_attenuation, 0.75f);

    // The first telling lands at once; the second waits for its time.
    constexpr std::chrono::steady_clock::time_point START{};
    clu.poll(START);
    TEST_CHECK_EQUAL(clu.tick(), 11u);
    TEST_CHECK_EQUAL(clu.creatureCount(), 1u);
    TEST_CHECK_EQUAL(clu.foods().size(), static_cast<std::size_t>(1u));
    TEST_CHECK_CLOSE(clu.foods().front().quantity, 1.0f, 1e-6f);
    clu.poll(START);
    TEST_CHECK_EQUAL(clu.tick(), 11u);
    TEST_CHECK(!clu.ended());

    // 0.1f is slightly longer than 100 ms. Step just inside each interval.
    clu.poll(START + std::chrono::milliseconds{101});
    TEST_CHECK_EQUAL(clu.tick(), 12u);
    clu.poll(START + std::chrono::milliseconds{201});
    TEST_CHECK(clu.ended());
    TEST_CHECK_EQUAL(clu.tick(), 13u);
    TEST_CHECK_CLOSE(clu.interpolated(1.0f).front().position[0], 13.0f, 1e-6f);
    TEST_CHECK_CLOSE(clu.foods().front().quantity, 0.8f, 1e-6f);
    clu.poll(); // Polling a played-out Disk is a no-op, never a throw.
    TEST_CHECK_EQUAL(clu.creatureCount(), 1u);
}

TEST_CASE(a_disk_starting_at_zero_waits_for_tick_one)
{
    const LinkLib::Library library{LinkLib::Library::besideExecutable()};
    const LnkClientVTable& link{library.vtable()};
    const TemporaryFile disk{"tgl-zero.disk"};
    {
        const Recorder recorder{recordDisk(link, disk.path().string(), 0u, 1.0f)};
        for (std::uint64_t tick{0u}; tick <= 1u; ++tick) {
            const LnkTickStateHeader header{.tick = tick, .creature_count = 1u, .food_count = 0u};
            const LnkCreatureState row{creature(7u, static_cast<float>(tick), 0.0f)};
            TEST_CHECK_EQUAL(link.send_tick_state(recorder.get(), &header, &row, nullptr), LNK_OK);
        }
        std::uint8_t remaining{0u};
        TEST_CHECK_EQUAL(link.flush(recorder.get(), &remaining), LNK_OK);
    }

    constexpr std::chrono::steady_clock::time_point START{};
    WorldClientLib::Client clu{disk.path()};
    clu.poll(START);
    TEST_CHECK_EQUAL(clu.tick(), 0u);
    TEST_CHECK_EQUAL(clu.creatureCount(), 1u);
    TEST_CHECK(!clu.ended());
    clu.poll(START + std::chrono::seconds{1} - std::chrono::steady_clock::duration{1});
    TEST_CHECK_EQUAL(clu.tick(), 0u);
    clu.poll(START + std::chrono::seconds{1});
    TEST_CHECK_EQUAL(clu.tick(), 1u);
    TEST_CHECK(clu.ended());
}

TEST_CASE(two_disks_with_the_same_name_never_share_a_file)
{
    const TemporaryFile first{"world.disk"};
    const TemporaryFile second{"world.disk"};
    TEST_CHECK(first.path().parent_path() != second.path().parent_path());
}

TEST_CASE(a_bad_tick_length_can_neither_stop_replay_nor_poison_the_blend)
{
    const LinkLib::Library library{LinkLib::Library::besideExecutable()};
    const LnkClientVTable& link{library.vtable()};
    const LnkWorldDefinition definition{WorldClientLib::worldDefinition()};
    for (const float dt : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 0.0f, -1.0f}) {
        const TemporaryFile disk{"clock.disk"};
        {
            LnkStatus status{LNK_PANIC};
            const Recorder recorder{
                link.record_open(disk.path().string().c_str(), link.world_fingerprint(&definition), 0u, dt, 0.75f, 0u, &status, nullptr, 0u), link.close};
            // Newer Link builds already refuse non-finite lengths at the writer.
            if (!std::isfinite(dt) && (status == LNK_REFUSED)) {
                TEST_CHECK(recorder == nullptr);
                TEST_CHECK(!std::filesystem::exists(disk.path()));
                continue;
            }
            TEST_CHECK_EQUAL(status, LNK_OK);
            TEST_CHECK(recorder != nullptr);
            for (std::uint64_t tick{0u}; tick <= 1u; ++tick) {
                const LnkTickStateHeader header{.tick = tick, .creature_count = 1u, .food_count = 0u};
                const LnkCreatureState row{creature(7u, 5.0f + static_cast<float>(tick), 0.0f)};
                TEST_CHECK_EQUAL(link.send_tick_state(recorder.get(), &header, &row, nullptr), LNK_OK);
            }
            std::uint8_t remaining{0u};
            TEST_CHECK_EQUAL(link.flush(recorder.get(), &remaining), LNK_OK);
        }

        constexpr std::chrono::steady_clock::time_point START{};
        constexpr std::chrono::microseconds STEP{31250};
        WorldClientLib::Client clu{disk.path()};
        TEST_CHECK(clu.poll(START));
        TEST_CHECK_EQUAL(clu.tick(), 0u);
        TEST_CHECK(!clu.poll(START + (STEP / 2)));
        TEST_CHECK(clu.poll(START + STEP));
        TEST_CHECK_EQUAL(clu.tick(), 1u);
        const float fraction{clu.blendFraction(START + STEP + (STEP / 2))};
        TEST_CHECK_EQUAL(fraction, 0.5f);
        const std::vector<WorldClientLib::InterpolatedCreature> picture{clu.interpolated(fraction)};
        TEST_CHECK_EQUAL(picture.size(), 1u);
        TEST_CHECK_EQUAL(picture.front().position[0], 5.5f);
    }
}

TEST_CASE(a_departure_waits_for_its_recorded_tick_before_the_empty_picture)
{
    const LinkLib::Library library{LinkLib::Library::besideExecutable()};
    const LnkClientVTable& link{library.vtable()};
    const TemporaryFile disk{"tgl-departure.disk"};
    {
        const Recorder recorder{recordDisk(link, disk.path().string(), 100u, 1.0f)};
        constexpr LnkTickStateHeader FIRST{.tick = 101u, .creature_count = 1u, .food_count = 0u};
        const LnkCreatureState row{creature(7u, 5.0f, 0.0f)};
        TEST_CHECK_EQUAL(link.send_tick_state(recorder.get(), &FIRST, &row, nullptr), LNK_OK);
        LnkDerez departure{};
        departure.tick = 102u;
        departure.creature_id = row.creature_id;
        TEST_CHECK_EQUAL(link.send_derez(recorder.get(), &departure), LNK_OK);
        constexpr LnkTickStateHeader NEXT{.tick = 102u, .creature_count = 0u, .food_count = 0u};
        TEST_CHECK_EQUAL(link.send_tick_state(recorder.get(), &NEXT, nullptr, nullptr), LNK_OK);
        std::uint8_t remaining{0u};
        TEST_CHECK_EQUAL(link.flush(recorder.get(), &remaining), LNK_OK);
    }
    constexpr std::chrono::steady_clock::time_point START{};
    WorldClientLib::Client clu{disk.path()};
    clu.poll(START);
    TEST_CHECK_EQUAL(clu.tick(), 101u);
    TEST_CHECK(clu.newest(7u) != nullptr);
    clu.poll(START + std::chrono::milliseconds{999});
    TEST_CHECK(clu.newest(7u) != nullptr);
    clu.poll(START + std::chrono::seconds{1});
    TEST_CHECK_EQUAL(clu.tick(), 102u);
    TEST_CHECK_EQUAL(clu.creatureCount(), 0u);
    TEST_CHECK(clu.ended());
}

TEST_CASE(a_rejected_first_row_cannot_set_the_replay_clock)
{
    const LinkLib::Library library{LinkLib::Library::besideExecutable()};
    const LnkClientVTable& link{library.vtable()};
    const TemporaryFile disk{"tgl-stale.disk"};
    {
        const Recorder recorder{recordDisk(link, disk.path().string(), 100u, 1.0f)};
        for (const std::uint64_t tick : {0u, 101u}) {
            const LnkTickStateHeader header{.tick = tick, .creature_count = 1u, .food_count = 0u};
            const LnkCreatureState row{creature(7u, static_cast<float>(tick), 0.0f)};
            TEST_CHECK_EQUAL(link.send_tick_state(recorder.get(), &header, &row, nullptr), LNK_OK);
        }
        std::uint8_t remaining{0u};
        TEST_CHECK_EQUAL(link.flush(recorder.get(), &remaining), LNK_OK);
    }
    WorldClientLib::Client clu{disk.path()};
    clu.poll(std::chrono::steady_clock::time_point{});
    TEST_CHECK_EQUAL(clu.tick(), 101u);
    TEST_CHECK(clu.newest(7u) != nullptr);
}

TEST_CASE(older_rows_and_departures_cannot_rewind_a_spectator)
{
    RehearsalMasterControl rehearsal{};
    std::future<void> server{std::async(std::launch::async, &RehearsalMasterControl::acceptAndWelcome, &rehearsal, 100u)};
    WorldClientLib::Client client{rehearsal.address(), PATIENCE};
    server.get();
    rehearsal.tellTick(102u, {creature(7u, 5.0f, 0.0f)});
    pollUntilTick(client, 102u);
    rehearsal.tellTick(102u, {creature(7u, 50.0f, 0.0f)});
    rehearsal.tellTick(101u, {creature(7u, 40.0f, 0.0f)});
    LnkDerez stale{};
    stale.tick = 101u;
    stale.creature_id = 7u;
    rehearsal.tellDerez(stale);
    LnkEvent event{};
    event.tick = 101u;
    event.creature_id = 7u;
    event.kind = LNK_EVENT_SCRATCH;
    event.strength = 1.0f;
    rehearsal.tellEvent(event);
    rehearsal.tellTick(103u, {creature(7u, 6.0f, 0.0f)});
    pollUntilTick(client, 103u);
    TEST_CHECK_EQUAL(client.interpolated(0.0f).front().position[0], 5.0f);
    TEST_CHECK(client.drainEvents().empty());
}

TEST_CASE(a_call_keeps_its_velocity_when_the_caller_has_already_left)
{
    RehearsalMasterControl rehearsal{};
    std::future<void> server{std::async(std::launch::async, &RehearsalMasterControl::acceptAndWelcome, &rehearsal, 100u)};
    WorldClientLib::Client client{rehearsal.address(), PATIENCE};
    server.get();
    LnkCreatureState caller{creature(7u, 5.0f, 0.0f)};
    caller.velocity[2] = -0.75f;
    rehearsal.tellTick(101u, {caller});
    LnkEvent call{};
    call.tick = 101u;
    call.creature_id = caller.creature_id;
    call.kind = LNK_EVENT_VOCALISATION;
    call.strength = 1.0f;
    rehearsal.tellEvent(call);
    rehearsal.tellTick(102u, {});
    pollUntilTick(client, 102u);
    const std::vector<WorldClientLib::SoundEvent> heard{client.drainEvents()};
    TEST_CHECK_EQUAL(heard.size(), 1u);
    TEST_CHECK_EQUAL(heard.front().m_event.tick, 101u);
    TEST_CHECK_EQUAL(heard.front().m_source_velocity.z, -0.75f);
}

TEST_CASE(a_departure_on_the_callers_tick_preserves_its_voice_and_scratch_velocity)
{
    RehearsalMasterControl rehearsal{};
    std::future<void> server{std::async(std::launch::async, &RehearsalMasterControl::acceptAndWelcome, &rehearsal, 100u)};
    WorldClientLib::Client client{rehearsal.address(), PATIENCE};
    server.get();
    LnkCreatureState caller{creature(7u, 5.0f, 0.0f)};
    caller.velocity[2] = -0.75f;
    rehearsal.tellTick(101u, {caller});
    LnkDerez departure{};
    departure.tick = 101u;
    departure.creature_id = caller.creature_id;
    rehearsal.tellDerez(departure);

    LnkEvent sound{};
    sound.tick = 101u;
    sound.creature_id = caller.creature_id;
    sound.strength = 1.0f;
    sound.kind = LNK_EVENT_VOCALISATION;
    rehearsal.tellEvent(sound);
    sound.kind = LNK_EVENT_SCRATCH;
    rehearsal.tellEvent(sound);
    sound.kind = LNK_EVENT_FOOD_GONE;
    rehearsal.tellEvent(sound);
    rehearsal.tellTick(102u, {});
    // A scratch without a row in the new snapshot cannot inherit tick 101's velocity.
    sound.tick = 102u;
    sound.kind = LNK_EVENT_SCRATCH;
    rehearsal.tellEvent(sound);
    rehearsal.tellTick(103u, {});
    pollUntilTick(client, 103u);

    const std::vector<WorldClientLib::SoundEvent> heard{client.drainEvents()};
    TEST_CHECK_EQUAL(heard.size(), 3u);
    TEST_CHECK_EQUAL(heard.at(0).m_event.kind, LNK_EVENT_VOCALISATION);
    TEST_CHECK_EQUAL(heard.at(0).m_source_velocity.z, -0.75f);
    TEST_CHECK_EQUAL(heard.at(1).m_event.kind, LNK_EVENT_SCRATCH);
    TEST_CHECK_EQUAL(heard.at(1).m_source_velocity.z, -0.75f);
    TEST_CHECK_EQUAL(heard.at(2).m_event.kind, LNK_EVENT_FOOD_GONE);
    TEST_CHECK_EQUAL(heard.at(2).m_source_velocity.z, 0.0f);
}

TEST_CASE(a_departure_between_snapshots_does_not_restart_the_survivors_blend)
{
    RehearsalMasterControl rehearsal{};
    std::future<void> server{std::async(std::launch::async, &RehearsalMasterControl::acceptAndWelcome, &rehearsal, 100u)};
    WorldClientLib::Client client{rehearsal.address(), PATIENCE};
    server.get();
    constexpr std::chrono::steady_clock::time_point START{};
    constexpr std::chrono::steady_clock::time_point REMOVAL{START + std::chrono::milliseconds{100}};
    constexpr std::chrono::steady_clock::time_point NEXT{REMOVAL + std::chrono::milliseconds{100}};
    const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
    rehearsal.tellTick(101u, {creature(7u, 5.0f, 0.0f), creature(8u, 1.0f, 0.0f)});
    rehearsal.tellTick(102u, {creature(7u, 6.0f, 0.0f), creature(8u, 1.0f, 0.0f)});
    while (client.tick() < 102u) {
        client.poll(START);
        TEST_CHECK(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    TEST_CHECK_EQUAL(client.blendFraction(REMOVAL), 1.0f);

    LnkDerez departure{};
    departure.tick = 103u;
    departure.creature_id = 8u;
    rehearsal.tellDerez(departure);
    while (client.tick() < 103u) {
        TEST_CHECK(!client.poll(REMOVAL));
        TEST_CHECK(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    TEST_CHECK_EQUAL(client.creatureCount(), 1u);
    TEST_CHECK_EQUAL(client.interpolated(client.blendFraction(REMOVAL)).at(0).position[0], 6.0f);

    // The row for 103 arrives in a separate poll, after the clock already reads 103.
    rehearsal.tellTick(103u, {creature(7u, 7.0f, 0.0f)});
    while (!client.poll(NEXT)) {
        TEST_CHECK(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    TEST_CHECK_EQUAL(client.interpolated(client.blendFraction(NEXT)).at(0).position[0], 6.0f);
    TEST_CHECK_EQUAL(client.interpolated(client.blendFraction(NEXT + std::chrono::microseconds{15625})).at(0).position[0], 6.5f);
    TEST_CHECK_EQUAL(client.interpolated(client.blendFraction(NEXT + std::chrono::milliseconds{100})).at(0).position[0], 7.0f);
}

TEST_CASE(a_late_call_after_departure_cannot_borrow_the_callers_old_tick)
{
    RehearsalMasterControl rehearsal{};
    std::future<void> server{std::async(std::launch::async, &RehearsalMasterControl::acceptAndWelcome, &rehearsal, 100u)};
    WorldClientLib::Client client{rehearsal.address(), PATIENCE};
    server.get();
    LnkCreatureState caller{creature(7u, 5.0f, 0.0f)};
    caller.velocity[2] = -0.75f;
    rehearsal.tellTick(101u, {caller});
    LnkDerez departure{};
    departure.tick = 102u;
    departure.creature_id = caller.creature_id;
    rehearsal.tellDerez(departure);
    LnkEvent call{};
    call.tick = 101u;
    call.creature_id = caller.creature_id;
    call.kind = LNK_EVENT_VOCALISATION;
    call.strength = 1.0f;
    rehearsal.tellEvent(call);
    // A later message proves the client has passed the call in the stream before we drain.
    rehearsal.tellTick(103u, {});
    pollUntilTick(client, 103u);
    TEST_CHECK(client.drainEvents().empty());
}

TEST_CASE(the_world_is_told_interpolated_and_ended)
{
    RehearsalMasterControl rehearsal{};

    std::future<void> server{std::async(std::launch::async, &RehearsalMasterControl::acceptAndWelcome, &rehearsal, 100u)};
    WorldClientLib::Client client{rehearsal.address(), PATIENCE};
    server.get();

    TEST_CHECK_EQUAL(client.welcome().current_tick, 100u);
    TEST_CHECK_EQUAL(client.tick(), 100u);
    TEST_CHECK_EQUAL(client.creatureCount(), 0u);

    // The first telling: a creature appears; with no previous telling, interpolation holds still.
    rehearsal.tellTick(101u, {creature(7u, 0.0f, 3.0f)});
    pollUntilTick(client, 101u);
    TEST_CHECK_EQUAL(client.creatureCount(), 1u);
    TEST_CHECK_CLOSE(client.interpolated(0.0f).front().position[0], 0.0f, 1e-6f);
    TEST_CHECK_CLOSE(client.interpolated(1.0f).front().position[0], 0.0f, 1e-6f);

    /*
        The second telling moves the creature and swings its yaw from 3.0 to -3.0 radians. The
        long way round is 6 radians; the short way crosses the pi seam and is about 0.283. A
        spectator that lerped naively would show the creature spinning almost a full circle for
        what was really a nudge - the halfway yaw must sit near pi, not near zero.
    */
    rehearsal.tellTick(102u, {creature(7u, 10.0f, -3.0f)});
    pollUntilTick(client, 102u);
    const std::vector<WorldClientLib::InterpolatedCreature> late{client.interpolated(0.0f)};
    const std::vector<WorldClientLib::InterpolatedCreature> fresh{client.interpolated(1.0f)};
    const std::vector<WorldClientLib::InterpolatedCreature> halfway{client.interpolated(0.5f)};
    TEST_CHECK_CLOSE(late.front().position[0], 0.0f, 1e-6f);
    TEST_CHECK_CLOSE(fresh.front().position[0], 10.0f, 1e-6f);
    TEST_CHECK_CLOSE(halfway.front().position[0], 5.0f, 1e-6f);
    TEST_CHECK_CLOSE(std::abs(halfway.front().yaw), 3.1415926f, 1e-3f);

    // An event arrives for the ears and drains exactly once.
    LnkEvent event{};
    event.tick = 102u;
    event.creature_id = 7u;
    event.kind = LNK_EVENT_VOCALISATION;
    event.strength = 0.9f;
    rehearsal.tellEvent(event);
    const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
    std::vector<WorldClientLib::SoundEvent> heard{};
    while (heard.empty()) {
        client.poll();
        heard = client.drainEvents();
        if (std::chrono::steady_clock::now() >= deadline) {
            throw std::runtime_error{"the event never arrived"};
        }
    }
    TEST_CHECK_EQUAL(heard.size(), 1u);
    TEST_CHECK_EQUAL(heard.front().m_event.creature_id, 7u);
    TEST_CHECK(client.drainEvents().empty());

    // A snapshot without the creature removes it: the broadcast is the whole world, so absence
    // is departure even if a DEREZ were lost.
    rehearsal.tellTick(103u, {});
    pollUntilTick(client, 103u);
    TEST_CHECK_EQUAL(client.creatureCount(), 0u);

    // The world ends with a BYE, and a spectator with no world has nothing left to watch.
    rehearsal.endTheWorld();
    try {
        const std::chrono::steady_clock::time_point end_deadline{std::chrono::steady_clock::now() + PATIENCE};
        for (;;) {
            client.poll();
            if (std::chrono::steady_clock::now() >= end_deadline) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        TEST_CHECK(false);
    } catch (const std::runtime_error& error) {
        const std::string message{error.what()};
        TEST_CHECK((message.find("BYE") != std::string::npos) || (message.find("gone") != std::string::npos));
    }
}

TEST_CASE(a_pinged_spectator_answers_pong_because_silence_gets_it_reaped)
{
    RehearsalMasterControl rehearsal{};
    std::future<void> server{std::async(std::launch::async, &RehearsalMasterControl::acceptAndWelcome, &rehearsal, 300u)};
    WorldClientLib::Client client{rehearsal.address(), PATIENCE};
    server.get();

    /*
        A spectator is legitimately mute - it never sends ACTIONS - so the PONG is the one proof
        of life the keepalive contract lets it give, and Master Control reaps a citizen that
        stays entirely silent past LNK_KEEPALIVE_DEAD_MILLIS. The first real heartbeat reaped
        this very client before poll() learnt this answer.
    */
    rehearsal.ping(0xC0FFEEu);
    const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + PATIENCE};
    bool answered{false};
    while (!answered) {
        client.poll();
        answered = rehearsal.sawPong(0xC0FFEEu);
        if (std::chrono::steady_clock::now() >= deadline) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    TEST_CHECK(answered);
}

TEST_CASE(the_orbs_of_each_telling_are_kept_and_a_gone_one_leaves_the_rows)
{
    RehearsalMasterControl rehearsal{};
    std::future<void> server{std::async(std::launch::async, &RehearsalMasterControl::acceptAndWelcome, &rehearsal, 400u)};
    WorldClientLib::Client client{rehearsal.address(), PATIENCE};
    server.get();
    TEST_CHECK(client.foods().empty());

    // Two orbs beside a creature: kept whole, in the world's order, so the stage can draw them.
    const LnkFoodState whole{.food_id = 11u, .position = {3.0f, 0.25f, -2.0f}, .radius = 0.25f, .quantity = 1.0f};
    const LnkFoodState half{.food_id = 12u, .position = {-4.0f, 0.25f, 5.0f}, .radius = 0.25f, .quantity = 0.5f};
    rehearsal.tellTick(401u, {creature(7u, 0.0f, 0.0f)}, {whole, half});
    pollUntilTick(client, 401u);
    TEST_CHECK_EQUAL(client.foods().size(), static_cast<std::size_t>(2u));
    TEST_CHECK_EQUAL(client.foods()[0].food_id, 11u);
    TEST_CHECK_CLOSE(client.foods()[0].position[0], 3.0f, 1e-6f);
    TEST_CHECK_EQUAL(client.foods()[1].food_id, 12u);
    TEST_CHECK_CLOSE(client.foods()[1].quantity, 0.5f, 1e-6f);

    // The half orb is eaten to nothing: the next telling no longer holds it, and neither does the
    // client - the broadcast is the whole world, for food as for creatures.
    rehearsal.tellTick(402u, {creature(7u, 0.0f, 0.0f)}, {whole});
    pollUntilTick(client, 402u);
    TEST_CHECK_EQUAL(client.foods().size(), static_cast<std::size_t>(1u));
    TEST_CHECK_EQUAL(client.foods()[0].food_id, 11u);

    rehearsal.tellTick(403u, {creature(7u, 0.0f, 0.0f)});
    pollUntilTick(client, 403u);
    TEST_CHECK(client.foods().empty());
}

TEST_CASE(a_derez_between_snapshots_removes_the_creature)
{
    RehearsalMasterControl rehearsal{};
    std::future<void> server{std::async(std::launch::async, &RehearsalMasterControl::acceptAndWelcome, &rehearsal, 200u)};
    WorldClientLib::Client client{rehearsal.address(), PATIENCE};
    server.get();

    rehearsal.tellTick(201u, {creature(3u, 1.0f, 0.0f), creature(4u, 2.0f, 0.0f)});
    pollUntilTick(client, 201u);
    TEST_CHECK_EQUAL(client.creatureCount(), 2u);

    LnkDerez derez{};
    derez.tick = 202u;
    derez.creature_id = 3u;
    rehearsal.tellDerez(derez);
    pollUntilTick(client, 202u);
    TEST_CHECK_EQUAL(client.creatureCount(), 1u);
    TEST_CHECK_EQUAL(client.interpolated(1.0f).front().creature_id, 4u);
}

int main()
{
    return static_cast<int>(TestingLib::runAll());
}
