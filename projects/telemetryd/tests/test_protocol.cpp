#include "protocol.hpp"
#include "test.h"

#include <string>

static bool is_invalid(const char *line)
{
    Command c = parse_line(line);
    return c.type == CmdType::Invalid && !c.error.empty();
}

TEST(commands)
{
    CHECK(parse_line("PING").type == CmdType::Ping);
    CHECK(parse_line("STATS").type == CmdType::Stats);
    CHECK(parse_line("SERVER").type == CmdType::Server);
    CHECK(parse_line("QUIT").type == CmdType::Quit);
    CHECK(parse_line("PING\r").type == CmdType::Ping); // CRLF clients
    CHECK(is_invalid("ping"));                         // case-sensitive
    CHECK(is_invalid("PING "));
}

TEST(valid_samples)
{
    Command c = parse_line("cpu.load 0.73");
    CHECK(c.type == CmdType::Sample);
    CHECK_STREQ(c.sample.name.c_str(), "cpu.load");
    CHECK(c.sample.value == 0.73);

    c = parse_line("if-eth0_rx.bytes -1.5e3\r");
    CHECK(c.type == CmdType::Sample);
    CHECK_STREQ(c.sample.name.c_str(), "if-eth0_rx.bytes");
    CHECK(c.sample.value == -1500.0);

    c = parse_line("x 42");
    CHECK(c.type == CmdType::Sample);
    CHECK(c.sample.value == 42.0);

    std::string longest(kMaxNameLen, 'n');
    CHECK(parse_line(longest + " 1").type == CmdType::Sample);
}

TEST(invalid_lines)
{
    CHECK(is_invalid(""));
    CHECK(is_invalid("\r"));
    CHECK(is_invalid("cpu"));             // no value
    CHECK(is_invalid(" 1"));              // empty name
    CHECK(is_invalid("cpu "));            // empty value
    CHECK(is_invalid("cpu  1"));          // two spaces
    CHECK(is_invalid("cpu 1 2"));         // extra token
    CHECK(is_invalid("cpu 1.0x"));        // trailing junk
    CHECK(is_invalid("cpu abc"));
    CHECK(is_invalid("cpu nan"));         // not finite
    CHECK(is_invalid("cpu inf"));
    CHECK(is_invalid("cpu 1e999"));       // overflows to inf
    CHECK(is_invalid("cpu/load 1"));      // bad name char
    CHECK(is_invalid("cpu\tload 1"));
    CHECK(is_invalid("cpu \t1"));
    std::string too_long(kMaxNameLen + 1, 'n');
    CHECK(is_invalid((too_long + " 1").c_str()));
}

TEST(does_not_read_past_the_view)
{
    // The line is a view into a bigger buffer (exactly how the server calls it).
    const char buf[] = "mem 12345";
    Command c = parse_line(std::string_view(buf, 6)); // "mem 12"
    CHECK(c.type == CmdType::Sample);
    CHECK(c.sample.value == 12.0);
}
