#include "tad/protocol/type_range.h"
#include "tad/protocol/message.h"
#include <gtest/gtest.h>
#include <cstdint>
#include <vector>

namespace {
    struct Range {
        int first;
        int last;   // inclusive
    };

    // Checks all 256 type values against the accepted ranges, written by hand from PROTOCOL.md 7.3.
    void expect_exactly(tad::ConnectionType connection, const std::vector<Range>& accepted) {
        for (int type = 0; type <= 0xFF; type++) {
            bool expected = false;
            for (const Range& range : accepted) {
                if (range.first <= type && type <= range.last) expected = true;
            }
            EXPECT_EQ(tad::is_type_allowed(connection, static_cast<std::uint8_t>(type)), expected)
                << "type " << type;
        }
    }

    constexpr bool allowed(tad::ConnectionType connection, tad::MessageType type) {
        return tad::is_type_allowed(connection, static_cast<std::uint8_t>(type));
    }
}

// Usable at compile time: this line fails to build if the function stops being constexpr.
static_assert(tad::is_type_allowed(tad::ConnectionType::AgentServer, 0x01), "Hello is allowed towards the server");

// --- every type value

TEST(TypeRange, AgentServerAcceptsExactly) {
    expect_exactly(tad::ConnectionType::AgentServer, {{0x01, 0x3F}});
}

TEST(TypeRange, LocalIpcAcceptsExactly) {
    expect_exactly(tad::ConnectionType::LocalIPC, {{0x01, 0x0F}, {0x80, 0xBF}});
}

// Status (0x03) is the one type accepted outside the envelope's own range.
TEST(TypeRange, RelayEnvelopeAcceptsExactly) {
    expect_exactly(tad::ConnectionType::RelayEnvelope, {{0x03, 0x03}, {0x40, 0x7F}});
}

// --- rules that must survive a change of the ranges

TEST(TypeRange, ZeroUnassignedAndExperimentalAreNeverAccepted) {
    const std::vector<tad::ConnectionType> connections{
        tad::ConnectionType::AgentServer,
        tad::ConnectionType::LocalIPC,
        tad::ConnectionType::RelayEnvelope
    };
    for (tad::ConnectionType connection : connections) {
        EXPECT_FALSE(tad::is_type_allowed(connection, 0x00));
        for (int type = 0xC0; type <= 0xFF; type++) {
            EXPECT_FALSE(tad::is_type_allowed(connection, static_cast<std::uint8_t>(type))) << "type " << type;
        }
    }
}

// An agent must not be able to use the CLI's messages through the server or a relay.
TEST(TypeRange, CliMessagesOnlyOnLocalIpc) {
    const std::vector<tad::MessageType> types{
        tad::MessageType::IpcHello,
        tad::MessageType::AgentInfoRequest,
        tad::MessageType::AgentInfoResponse
    };
    for (tad::MessageType type : types) {
        EXPECT_TRUE(allowed(tad::ConnectionType::LocalIPC, type));
        EXPECT_FALSE(allowed(tad::ConnectionType::AgentServer, type));
        EXPECT_FALSE(allowed(tad::ConnectionType::RelayEnvelope, type));
    }
}

// Of the connection basics, only Status may travel inside an envelope: a peer can't send
// another peer a Hello or a Goodbye.
TEST(TypeRange, OnlyStatusOfTheBasicsInsideEnvelope) {
    EXPECT_TRUE(allowed(tad::ConnectionType::RelayEnvelope, tad::MessageType::Status));
    EXPECT_FALSE(allowed(tad::ConnectionType::RelayEnvelope, tad::MessageType::Hello));
    EXPECT_FALSE(allowed(tad::ConnectionType::RelayEnvelope, tad::MessageType::Welcome));
    EXPECT_FALSE(allowed(tad::ConnectionType::RelayEnvelope, tad::MessageType::Ping));
    EXPECT_FALSE(allowed(tad::ConnectionType::RelayEnvelope, tad::MessageType::PingAck));
    EXPECT_FALSE(allowed(tad::ConnectionType::RelayEnvelope, tad::MessageType::Goodbye));
}

// An envelope inside an envelope would let a peer nest frames.
TEST(TypeRange, EnvelopesDontNest) {
    EXPECT_FALSE(tad::is_type_allowed(tad::ConnectionType::RelayEnvelope, 0x30));
    EXPECT_FALSE(tad::is_type_allowed(tad::ConnectionType::RelayEnvelope, 0x31));
}
