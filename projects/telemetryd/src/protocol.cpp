#include "protocol.hpp"

#include <cmath>
#include <cstdlib>


Command parse_line(std::string_view line)
{
    // TODO: implement the rules in protocol.hpp. Suggested order:
    //   strip one '\r' → empty? → exact commands → split at the first space → validate the name
    //   → validate the value (copy to std::string for strtod; check `end` consumed everything;
    //   std::isfinite). Return a Command with a short error on every failure.
    (void)line;
    Command c;
    c.type = CmdType::Invalid;
    c.error = "not implemented";
    return c;
}
