// protocol: the line-based wire protocol (one command per '\n'-terminated line).
//
//   <name> <value>   a telemetry sample, e.g. "cpu.load 0.73"   → no reply (fire-and-forget)
//   PING             → "PONG"
//   STATS            → one "metric <name> count=.. sum=.. min=.. max=.. mean=.." line per metric,
//                      sorted by name, then "END"
//   SERVER           → "connections=.. active=.. received=.. processed=.. errors=.. queue=.."
//   QUIT             → "BYE", then the server closes the connection
//   anything else    → "ERR <reason>"
//
// Parsing rules (strict: this is the trust boundary, every byte comes from the network):
//   - one trailing '\r' is stripped (so telnet/nc CRLF works)
//   - commands match exactly (case-sensitive)
//   - sample name: 1..64 chars from [A-Za-z0-9_.-]
//   - exactly ONE space between name and value, nothing before or after
//   - value: the whole token must parse as a double (strtod) and be finite (no nan/inf)
#pragma once

#include <string>
#include <string_view>

inline constexpr std::size_t kMaxNameLen = 64;

struct Sample {
    std::string name;
    double value = 0.0;
};

enum class CmdType { Sample, Ping, Stats, Server, Quit, Invalid };

struct Command {
    CmdType type = CmdType::Invalid;
    Sample sample;      // valid when type == Sample
    std::string error;  // short reason when type == Invalid, e.g. "bad name", "bad value", "empty line"
};

Command parse_line(std::string_view line);
