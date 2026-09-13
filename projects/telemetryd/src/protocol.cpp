#include "protocol.hpp"

#include <cmath>
#include <cstdlib>

static Command invalid(const char *why)
{
    Command c;
    c.type = CmdType::Invalid;
    c.error = why;
    return c;
}

static bool valid_name_char(char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' ||
           ch == '.' || ch == '-';
}

Command parse_line(std::string_view line)
{
    if (!line.empty() && line.back() == '\r')
        line.remove_suffix(1);
    if (line.empty())
        return invalid("empty line");

    Command c;
    if (line == "PING") { c.type = CmdType::Ping; return c; }
    if (line == "STATS") { c.type = CmdType::Stats; return c; }
    if (line == "SERVER") { c.type = CmdType::Server; return c; }
    if (line == "QUIT") { c.type = CmdType::Quit; return c; }

    std::size_t sp = line.find(' ');
    if (sp == std::string_view::npos)
        return invalid("expected '<name> <value>'");
    std::string_view name = line.substr(0, sp);
    std::string_view value = line.substr(sp + 1);

    if (name.empty() || name.size() > kMaxNameLen)
        return invalid("bad name");
    for (char ch : name)
        if (!valid_name_char(ch))
            return invalid("bad name");

    if (value.empty() || value.find(' ') != std::string_view::npos)
        return invalid("bad value");
    // strtod needs a NUL-terminated string; a string_view isn't one. Copy (values are short).
    std::string tok(value);
    char *end = nullptr;
    double v = std::strtod(tok.c_str(), &end);
    if (end != tok.c_str() + tok.size() || !std::isfinite(v))
        return invalid("bad value");
    // strtod accepts leading whitespace; we already rejected spaces, but also reject tabs etc.
    if (tok[0] == '\t' || tok[0] == '\n' || tok[0] == '\v' || tok[0] == '\f')
        return invalid("bad value");

    c.type = CmdType::Sample;
    c.sample.name = std::string(name);
    c.sample.value = v;
    return c;
}
