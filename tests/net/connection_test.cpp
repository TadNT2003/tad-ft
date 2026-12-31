#include "tad/net/connection.h"
#include "tad/common/constants.h"
#include "tad/protocol/frame.h"
#include "tad/protocol/frame_encoder.h"
#include "tad/protocol/message.h"
#include <asio/buffer.hpp>
#include <asio/io_context.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/read.hpp>
#include <asio/socket_base.hpp>
#include <asio/write.hpp>
#include <gtest/gtest.h>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

// These tests use real sockets on 127.0.0.1. The connection under test is one end; `peer_` is a plain socket at the
// other end, so a test decides exactly which bytes arrive and when. Everything runs on one thread, inside `io_`.

namespace {
    using tcp = asio::ip::tcp;
    using Bytes = std::vector<std::uint8_t>;
    using namespace std::chrono_literals;

    constexpr std::uint8_t kPing = static_cast<std::uint8_t>(tad::MessageType::Ping);
    const Bytes kMagic = {0x54, 0x41, 0x44, 0x46};  // "TADF"

    Bytes encoded(std::uint8_t type, std::uint16_t request_id, Bytes payload = {}) {
        tad::Frame frame;
        frame.type = type;
        frame.request_id = request_id;
        frame.payload = std::move(payload);
        return tad::FrameEncoder{}.encode(frame);
    }

    Bytes join(std::initializer_list<Bytes> parts) {
        Bytes all;
        for (const Bytes& part : parts) all.insert(all.end(), part.begin(), part.end());
        return all;
    }

    tad::Frame ping(std::uint16_t request_id, Bytes payload = {}) {
        tad::Frame frame;
        frame.type = kPing;
        frame.request_id = request_id;
        frame.payload = std::move(payload);
        return frame;
    }

    class ConnectionTest : public ::testing::Test {
        protected:
            // Connects `peer_` to a new connection and starts it
            void open(bool is_accepting) {
                frames_.clear();
                closed_count_ = 0;
                peer_ = tcp::socket(io_);

                tcp::acceptor acceptor(io_, tcp::endpoint(asio::ip::make_address("127.0.0.1"), 0));
                peer_.connect(acceptor.local_endpoint());
                peer_.set_option(tcp::no_delay(true));

                auto connection = std::make_shared<tad::Connection>(
                    acceptor.accept(), tad::ConnectionType::AgentServer, is_accepting);
                connection->on_frame([this](const tad::Frame& frame) { frames_.push_back(frame); });
                connection->on_closed([this] { ++closed_count_; });
                connection->start();
                connection_ = connection;  // weak: only the pending operations keep it alive
            }

            void peer_sends(Bytes bytes) {
                auto data = std::make_shared<Bytes>(std::move(bytes));
                asio::async_write(peer_, asio::buffer(*data), [data](std::error_code, std::size_t) {});
            }

            // Runs handlers until `done()` is true, for at most 5 s
            template <typename Predicate>
            bool run_until(Predicate done) {
                return run_for_at_most(5s, done);
            }

            template <typename Predicate>
            bool run_for_at_most(std::chrono::milliseconds limit, Predicate done) {
                const auto deadline = std::chrono::steady_clock::now() + limit;
                while (!done() && std::chrono::steady_clock::now() < deadline) {
                    io_.restart();
                    io_.run_one_for(10ms);
                }
                return done();
            }

            // Gives handlers that shouldn't run the chance to run
            void settle() {
                io_.restart();
                io_.run_for(20ms);
            }

            bool wait_for_frames(std::size_t count) {
                return run_until([&] { return frames_.size() >= count; });
            }

            // Reads exactly `size` bytes at the peer, or fewer if the connection ends first
            Bytes peer_receives(std::size_t size) {
                Bytes data(size);
                std::size_t received = 0;
                bool is_done = false;
                asio::async_read(peer_, asio::buffer(data), [&](std::error_code, std::size_t count) {
                    received = count;
                    is_done = true;
                });
                if (!run_until([&] { return is_done; })) {
                    peer_.cancel();  // the handler refers to local variables, so it has to run before returning
                    run_until([&] { return is_done; });
                }
                data.resize(received);
                return data;
            }

            // Waits for the end, then checks that it's reported once and that the connection is freed
            void expect_closed_once() {
                EXPECT_TRUE(run_until([&] { return closed_count_ > 0; })) << "on_closed was never called";
                settle();
                EXPECT_EQ(closed_count_, 1);
                EXPECT_TRUE(connection_.expired()) << "the connection is still alive";
            }

            asio::io_context io_;
            tcp::socket peer_{io_};
            std::weak_ptr<tad::Connection> connection_;
            std::vector<tad::Frame> frames_;
            int closed_count_ = 0;
    };
}

// --- Start: the accepting side checks the magic value

TEST_F(ConnectionTest, AcceptingMagicAndFrameInOneWrite) {
    open(true);
    peer_sends(join({kMagic, encoded(kPing, 9, {1, 2, 3})}));

    ASSERT_TRUE(wait_for_frames(1)) << "the bytes after the magic value were lost";
    EXPECT_EQ(frames_[0].type, kPing);
    EXPECT_EQ(frames_[0].request_id, 9);
    EXPECT_EQ(frames_[0].payload, (Bytes{1, 2, 3}));
    EXPECT_EQ(closed_count_, 0);
    EXPECT_FALSE(connection_.expired());
}

TEST_F(ConnectionTest, AcceptingMagicAloneThenFrame) {
    open(true);
    peer_sends(kMagic);
    settle();
    EXPECT_EQ(closed_count_, 0);

    peer_sends(encoded(kPing, 1));
    EXPECT_TRUE(wait_for_frames(1));
}

TEST_F(ConnectionTest, AcceptingEverythingByteByByte) {
    open(true);
    for (std::uint8_t byte : join({kMagic, encoded(kPing, 1, {1, 2, 3})})) {
        EXPECT_TRUE(frames_.empty());
        peer_sends({byte});
        settle();
    }

    ASSERT_TRUE(wait_for_frames(1));
    EXPECT_EQ(frames_[0].payload, (Bytes{1, 2, 3}));
}

TEST_F(ConnectionTest, AcceptingWrongMagicClosesWithoutAnswer) {
    const std::vector<Bytes> wrong_values = {
        {0x54, 0x41, 0x44, 0x47},  // only the last byte differs
        {0x46, 0x44, 0x41, 0x54},  // reversed byte order
        {'G', 'E', 'T', ' '},
        {0, 0, 0, 0},
    };
    for (const Bytes& wrong : wrong_values) {
        SCOPED_TRACE(::testing::PrintToString(wrong));
        open(true);
        peer_sends(join({wrong, encoded(kPing, 1)}));
        expect_closed_once();
        EXPECT_TRUE(frames_.empty());

        Bytes answer(1);
        std::error_code error;
        EXPECT_EQ(asio::read(peer_, asio::buffer(answer), error), 0u);
        EXPECT_TRUE(error);
    }
}

TEST_F(ConnectionTest, AcceptingPeerClosesDuringMagic) {
    for (std::size_t sent = 0; sent < kMagic.size(); ++sent) {
        SCOPED_TRACE(sent);
        open(true);
        peer_sends(Bytes(kMagic.begin(), kMagic.begin() + static_cast<std::ptrdiff_t>(sent)));
        settle();
        peer_.close();
        expect_closed_once();
    }
}

// --- Start: the opening side sends the magic value and expects none

TEST_F(ConnectionTest, OpeningSendsMagicFirst) {
    open(false);
    Bytes received(kMagic.size());
    bool is_read = false;
    asio::async_read(peer_, asio::buffer(received), [&](std::error_code error, std::size_t) { is_read = !error; });

    ASSERT_TRUE(run_until([&] { return is_read; }));
    EXPECT_EQ(received, kMagic);
}

TEST_F(ConnectionTest, OpeningReceivesFramesWithoutMagic) {
    open(false);
    peer_sends(encoded(kPing, 4));

    ASSERT_TRUE(wait_for_frames(1));
    EXPECT_EQ(frames_[0].request_id, 4);
}

// --- Receiving frames

TEST_F(ConnectionTest, ManyFramesInOneWrite) {
    constexpr std::uint16_t kCount = 500;
    Bytes bytes = kMagic;
    for (std::uint16_t id = 0; id < kCount; ++id) bytes = join({bytes, encoded(kPing, id, {1})});
    open(true);
    peer_sends(bytes);

    ASSERT_TRUE(wait_for_frames(kCount));
    settle();
    ASSERT_EQ(frames_.size(), kCount);
    for (std::uint16_t id = 0; id < kCount; ++id) EXPECT_EQ(frames_[id].request_id, id);
}

TEST_F(ConnectionTest, LargestPayload) {
    Bytes payload(tad::MaxPayloadSize);
    for (std::size_t i = 0; i < payload.size(); ++i) payload[i] = static_cast<std::uint8_t>(i % 251);
    open(true);
    peer_sends(join({kMagic, encoded(kPing, 1, payload)}));

    ASSERT_TRUE(wait_for_frames(1));
    EXPECT_TRUE(frames_[0].payload == payload);  // EXPECT_EQ would print 1 MiB on failure
}

// --- Sending frames

TEST_F(ConnectionTest, SendOneFrame) {
    open(true);
    connection_.lock()->send(ping(0x1234, {0xAA, 0xBB}));

    EXPECT_EQ(peer_receives(9), (Bytes{0x00, 0x00, 0x02, kPing, 0x00, 0x12, 0x34, 0xAA, 0xBB}));
    EXPECT_EQ(closed_count_, 0);
}

TEST_F(ConnectionTest, SendAfterStartComesAfterTheMagic) {
    open(false);
    connection_.lock()->send(ping(1, {7}));

    const Bytes expected = join({kMagic, encoded(kPing, 1, {7})});
    EXPECT_EQ(peer_receives(expected.size()), expected);
}

TEST_F(ConnectionTest, SendManyFramesKeepsTheirOrder) {
    open(true);
    Bytes expected;
    {
        auto connection = connection_.lock();
        // Different sizes, all sent before the first write can finish
        for (std::uint16_t id = 0; id < 300; ++id) {
            const Bytes payload(id, static_cast<std::uint8_t>(id));
            connection->send(ping(id, payload));
            expected = join({expected, encoded(kPing, id, payload)});
        }
    }
    EXPECT_TRUE(peer_receives(expected.size()) == expected);
}

TEST_F(ConnectionTest, SendAgainAfterTheQueueIsEmpty) {
    open(true);
    for (std::uint16_t id = 0; id < 3; ++id) {
        connection_.lock()->send(ping(id));
        EXPECT_EQ(peer_receives(tad::FrameHeaderSize), encoded(kPing, id));
        settle();
    }
}

TEST_F(ConnectionTest, SendInsideTheFrameCallback) {
    open(true);
    connection_.lock()->on_frame([this](const tad::Frame& frame) {
        connection_.lock()->send(ping(frame.request_id, {0xFF}));
    });
    peer_sends(join({kMagic, encoded(kPing, 1), encoded(kPing, 2)}));

    const Bytes expected = join({encoded(kPing, 1, {0xFF}), encoded(kPing, 2, {0xFF})});
    EXPECT_EQ(peer_receives(expected.size()), expected);
}

TEST_F(ConnectionTest, SendOversizedPayloadThrowsAndChangesNothing) {
    open(true);
    EXPECT_THROW(connection_.lock()->send(ping(1, Bytes(tad::MaxPayloadSize + 1))), std::length_error);

    connection_.lock()->send(ping(2));
    EXPECT_EQ(peer_receives(tad::FrameHeaderSize), encoded(kPing, 2));
    EXPECT_EQ(closed_count_, 0);
}

// --- The send queue limit. No handler runs between the calls to send(), so every frame is still waiting

TEST_F(ConnectionTest, SendQueueFullIsAllowed) {
    open(true);
    const Bytes payload(tad::MaxFrameQueueSize / 4 - tad::FrameHeaderSize);  // 4 frames are exactly the limit
    for (std::uint16_t id = 0; id < 4; ++id) connection_.lock()->send(ping(id, payload));
    EXPECT_EQ(closed_count_, 0);

    // Once they're sent, there's room again
    EXPECT_EQ(peer_receives(tad::MaxFrameQueueSize).size(), tad::MaxFrameQueueSize);
    settle();
    for (std::uint16_t id = 0; id < 4; ++id) connection_.lock()->send(ping(id, payload));
    EXPECT_EQ(closed_count_, 0);
    EXPECT_EQ(peer_receives(tad::MaxFrameQueueSize).size(), tad::MaxFrameQueueSize);
}

TEST_F(ConnectionTest, SendQueueAboveTheLimitCloses) {
    open(true);
    {
        auto connection = connection_.lock();
        const Bytes payload(tad::MaxFrameQueueSize / 4 - tad::FrameHeaderSize);
        for (std::uint16_t id = 0; id < 4; ++id) connection->send(ping(id, payload));
        connection->send(ping(4));  // even an empty frame is too much
        EXPECT_EQ(closed_count_, 1);
        connection->send(ping(5));  // ignored: the connection is closed
    }
    expect_closed_once();
}

TEST_F(ConnectionTest, NoFrameIsDeliveredAfterClosing) {
    open(true);
    peer_sends(kMagic);
    settle();
    asio::write(peer_, asio::buffer(encoded(kPing, 1)));
    std::this_thread::sleep_for(50ms);  // the read has finished, but its handler hasn't run yet
    {
        auto connection = connection_.lock();
        const Bytes payload(tad::MaxPayloadSize);
        for (std::uint16_t id = 0; id < 4; ++id) connection->send(ping(id, payload));
        ASSERT_EQ(closed_count_, 1);
    }
    expect_closed_once();
    EXPECT_TRUE(frames_.empty()) << "on_frame was called after on_closed";
}

// --- The end of a connection

TEST_F(ConnectionTest, DisallowedTypeCloses) {
    open(true);
    // 0x80 is only for CLI <-> agent. The frame after it must not be delivered
    peer_sends(join({kMagic, encoded(kPing, 1), encoded(0x80, 2), encoded(kPing, 3)}));
    expect_closed_once();
    ASSERT_EQ(frames_.size(), 1u);
    EXPECT_EQ(frames_[0].request_id, 1);
}

TEST_F(ConnectionTest, OversizedFrameCloses) {
    open(true);
    // The header alone is enough: length 1 MiB + 1
    peer_sends(join({kMagic, encoded(kPing, 1), {0x10, 0x00, 0x01, kPing, 0x00, 0x00, 0x02}}));
    expect_closed_once();
    EXPECT_EQ(frames_.size(), 1u);
}

TEST_F(ConnectionTest, PeerDisconnects) {
    open(true);
    peer_sends(join({kMagic, encoded(kPing, 1)}));
    ASSERT_TRUE(wait_for_frames(1));
    peer_.close();
    expect_closed_once();
}

TEST_F(ConnectionTest, PeerDisconnectsInTheMiddleOfAFrame) {
    open(true);
    peer_sends(join({kMagic, {0x00, 0x00, 0x03, kPing}}));
    settle();
    peer_.close();
    expect_closed_once();
    EXPECT_TRUE(frames_.empty());
}

TEST_F(ConnectionTest, MissingCallbacksAreAllowed) {
    open(true);
    auto connection = connection_.lock();
    ASSERT_TRUE(connection);
    connection->on_frame(nullptr);
    connection->on_closed(nullptr);
    connection.reset();

    peer_sends(join({kMagic, encoded(kPing, 1)}));
    settle();
    peer_.close();
    EXPECT_TRUE(run_until([&] { return connection_.expired(); }));
}

// --- Graceful close. `peer_receives(size + 1)` returns `size` bytes only if the stream ended after them. If on_closed
// hasn't run at that point, the end came from the shutdown, not from closing the socket

TEST_F(ConnectionTest, CloseWithNothingToSend) {
    open(true);
    peer_sends(kMagic);
    settle();
    connection_.lock()->close();

    EXPECT_TRUE(peer_receives(1).empty());
    EXPECT_EQ(closed_count_, 0) << "it should wait for the peer to close";
    peer_.close();
    EXPECT_TRUE(run_for_at_most(1s, [&] { return closed_count_ > 0; })) << "the peer's end wasn't noticed";
    expect_closed_once();
}

TEST_F(ConnectionTest, CloseSendsTheWholeQueueFirst) {
    open(true);
    Bytes expected;
    {
        auto connection = connection_.lock();
        for (std::uint16_t id = 0; id < 3; ++id) {
            const Bytes payload(tad::MaxPayloadSize, static_cast<std::uint8_t>(id));
            connection->send(ping(id, payload));
            const Bytes bytes = encoded(kPing, id, payload);
            expected.insert(expected.end(), bytes.begin(), bytes.end());
        }
        connection->close();
    }

    EXPECT_TRUE(peer_receives(expected.size() + 1) == expected);
    EXPECT_EQ(closed_count_, 0);
    peer_.close();
    expect_closed_once();
}

TEST_F(ConnectionTest, CloseInsideTheFrameCallback) {
    open(true);
    connection_.lock()->on_frame([this](const tad::Frame& frame) {
        frames_.push_back(frame);
        auto connection = connection_.lock();
        connection->send(ping(frame.request_id, {0xFF}));
        connection->close();
    });
    peer_sends(join({kMagic, encoded(kPing, 1), encoded(kPing, 2)}));

    const Bytes answer = encoded(kPing, 1, {0xFF});
    EXPECT_EQ(peer_receives(answer.size() + 1), answer);
    EXPECT_EQ(closed_count_, 0);
    peer_.close();
    EXPECT_TRUE(run_for_at_most(1s, [&] { return closed_count_ > 0; })) << "the peer's end wasn't noticed";
    expect_closed_once();
    EXPECT_EQ(frames_.size(), 1u) << "a frame was delivered after close()";
}

TEST_F(ConnectionTest, CloseDiscardsWhatStillArrives) {
    open(true);
    peer_sends(kMagic);
    settle();
    connection_.lock()->close();

    // Valid frames, a disallowed type and an oversized length: none of it matters any more
    peer_sends(join({encoded(kPing, 1), encoded(kPing, 2), encoded(0x80, 3), {0xFF, 0xFF, 0xFF, kPing, 0, 0, 4}}));
    settle();
    peer_sends(encoded(kPing, 5));
    settle();
    EXPECT_TRUE(frames_.empty()) << "a frame was delivered after close()";
    EXPECT_EQ(closed_count_, 0);

    peer_.close();
    EXPECT_TRUE(run_for_at_most(1s, [&] { return closed_count_ > 0; })) << "the peer's end wasn't noticed";
    expect_closed_once();
}

TEST_F(ConnectionTest, CloseIgnoresLaterCalls) {
    open(true);
    {
        auto connection = connection_.lock();
        connection->send(ping(1));
        connection->close();
        connection->send(ping(2));
        connection->close();
    }
    EXPECT_EQ(peer_receives(2 * tad::FrameHeaderSize), encoded(kPing, 1));
    peer_.close();
    expect_closed_once();
}

TEST_F(ConnectionTest, CloseGivesUpOnASilentPeer) {
    open(true);
    const auto start = std::chrono::steady_clock::now();
    connection_.lock()->close();
    expect_closed_once();

    const auto elapsed = std::chrono::steady_clock::now() - start;
    EXPECT_GE(elapsed, 1900ms);
    EXPECT_LE(elapsed, 3500ms);
}

TEST_F(ConnectionTest, CloseAfterThePeerIsGoneDoesNotThrow) {
    open(true);
    peer_sends(kMagic);
    settle();
    peer_.set_option(asio::socket_base::linger(true, 0));  // close with a reset, like a crashed program
    peer_.close();
    std::this_thread::sleep_for(50ms);  // the reset has arrived, but no handler has run yet

    EXPECT_NO_THROW(connection_.lock()->close());
    expect_closed_once();
}
